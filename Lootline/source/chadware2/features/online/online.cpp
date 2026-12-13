#include "../../../lootline_features.h"
#ifdef LOOTLINE_ONLINE

#include "online.h"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../../utils/entity_scan.h"
#include "../../utils/schema/schema.h"
#include "../skinchanger/item_schema.h"
#include "../skinchanger/skin_application.h"
#include "../skinchanger/knife_model_changer.h"
#include "../skinchanger/glove_changer.h"
#include "../skinchanger/skinchanger.h"
#include "../unboxer/unboxer.h"
#include "../../config/config.h"
#include "../../interfaces/interfaces.h"

#include <cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h>
#include <cs2/entity/C_CSWeaponBase/C_CSWeaponBase.h>

namespace
{
    // ── Steam's flat API (steam_api64.dll, loaded by CS2) ──
    // SteamNetworkingIdentity (steamnetworkingtypes.h, pack 1): type, size, then a 128-byte union (steamID64 first)
#pragma pack(push, 1)
    struct Identity
    {
        int type = 0;
        int size = 0;
        std::uint64_t steamId = 0;
        char rest[120]{};
    };
#pragma pack(pop)
    static_assert(sizeof(Identity) == 136);

    constexpr int IDENTITY_STEAMID = 16;    // k_ESteamNetworkingIdentityType_SteamID

    // SteamNetworkingMessage_t (pack 8): data +0, size +8, peer identity +16 (136 bytes), ... release +184
    constexpr std::size_t MSG_DATA = 0;
    constexpr std::size_t MSG_SIZE = 8;
    constexpr std::size_t MSG_PEER = 16;
    constexpr std::size_t MSG_RELEASE = 184;

    constexpr int SEND_RELIABLE = 8;        // k_nSteamNetworkingSend_Reliable
    constexpr int SEND_RESTART = 32;        // k_nSteamNetworkingSend_AutoRestartBrokenSession
    constexpr int RESULT_OK = 1;            // k_EResultOK
    constexpr int CONFIG_ICE_ENABLE = 104;  // k_ESteamNetworkingConfig_P2P_Transport_ICE_Enable
    constexpr int ICE_DISABLE = 0;          // "do not do any ICE work at all or share any IP addresses with peer"
    constexpr int ICE_DEFAULT = -1;
    constexpr int CHANNEL = 7417;           // Lootline's own channel

    // SteamNetConnectionInfo_t (pack 8, 696 bytes): state +176, end reason +180, end debug text +184 (128 chars)
    constexpr std::size_t INFO_SIZE = 1024;
    constexpr std::size_t INFO_END_REASON = 180;
    constexpr std::size_t INFO_END_DEBUG = 184;
    constexpr int STATE_UNREAD = -100;

    using GetInterfaceFn = void*(__cdecl*)();
    using SendFn = int(__cdecl*)(void* self, const Identity* to, const void* data, std::uint32_t size, int flags, int channel);
    using ReceiveFn = int(__cdecl*)(void* self, int channel, void** out, int max);
    using CloseFn = bool(__cdecl*)(void* self, const Identity* who);
    using AcceptFn = bool(__cdecl*)(void* self, const Identity* who);
    using InfoFn = int(__cdecl*)(void* self, const Identity* who, void* info, void* quickStatus);
    using SteamIdFn = std::uint64_t(__cdecl*)(void* user);
    using SetIntFn = bool(__cdecl*)(void* utils, int config, std::int32_t value);
    using ReleaseFn = void(__cdecl*)(void* message);

    struct Steam
    {
        bool tried = false;
        bool ok = false;
        void* messages = nullptr;       // sends, accepts, sessions: CS2's own copy when there is one (see ResolveSteam)
        void* utils = nullptr;
        void* otherMessages = nullptr;  // the Steam client's copy then: read too
        void* otherUtils = nullptr;
        bool inProcess = false;
        SendFn send = nullptr;
        ReceiveFn receive = nullptr;
        CloseFn close = nullptr;
        AcceptFn accept = nullptr;      // optional: a session a player in your match asked for
        InfoFn info = nullptr;          // optional: why a session isn't working (the log / the menu)
        SetIntFn setInt = nullptr;
        std::uint64_t me = 0;
    } g_steam;

    // ── the packets ──
#pragma pack(push, 1)
    struct Header
    {
        char magic[4];              // "LOOT"
        std::uint8_t version;
        std::uint8_t type;
        std::uint8_t count;
        std::uint8_t flags;
    };

    struct Entry
    {
        std::uint16_t definition;
        std::uint16_t paintKit;     // 0: none (a vanilla knife, an agent)
        std::uint32_t seed;
        float wear;
        std::int32_t statTrak;      // -1: none
        std::uint8_t kind;          // KIND_*
        std::uint8_t pad[3];
    };
#pragma pack(pop)
    static_assert(sizeof(Header) == 8 && sizeof(Entry) == 20);

    // v2 (2026-11-20): knife, gloves and agent too (v1 had guns only, 16-byte entries)
    constexpr std::uint8_t VERSION = 2;
    constexpr std::uint8_t KIND_GUN = 0;
    constexpr std::uint8_t KIND_KNIFE = 1;
    constexpr std::uint8_t KIND_GLOVES = 2;
    constexpr std::uint8_t KIND_AGENT = 3;
    constexpr std::uint8_t PACKET_LOADOUT = 1;
    constexpr std::uint8_t FLAG_ANSWER_ME = 1;   // a hello: send yours back
    constexpr int MAX_ENTRIES = 64;

    // one player's Lootline looks
    struct Loadout
    {
        std::unordered_map<std::uint16_t, Entry> guns;
        Entry knife{};      // definition 0: none (gloves, agent too)
        Entry gloves{};
        Entry agent{};

        bool Empty() const { return guns.empty() && !knife.definition && !gloves.definition && !agent.definition; }
    };

    // ── the players ──
    struct Peer
    {
        std::string name;
        std::uint32_t account = 0;
        bool here = false;              // in this match now
        bool lootline = false;          // has sent us a packet
        ULONGLONG heardAt = 0;
        ULONGLONG sentAt = 0;
        std::uint64_t sentHash = 0;
        Loadout loadout;
        // why it doesn't answer (the log, the menu)
        int helloResult = 0;            // SendMessageToUser's last result for a hello (0: none sent yet)
        ULONGLONG firstHelloAt = 0;
        int state = STATE_UNREAD;       // Steam's session state with them
        int endReason = 0;
        int stateLines = 0;
    };

    std::unordered_map<std::uint64_t, Peer> g_peers;            // by SteamID (game thread)
    std::unordered_map<std::uintptr_t, std::uint64_t> g_applied; // guns we painted -> what we put on
    bool g_active = false;
    bool g_iceSet = false;
    ULONGLONG g_nextScan = 0, g_nextApply = 0, g_nextView = 0;
    std::vector<std::uint8_t> g_packet;                          // ours, rebuilt every scan
    std::uint64_t g_packetHash = 0;
    Loadout g_mine;                                               // ours, for "My skins on bots"

    std::mutex g_viewMutex;
    std::vector<Online::PeerView> g_view;
    std::string g_status = "Off";

    void SetStatus(const std::string& status)
    {
        const std::lock_guard lock(g_viewMutex);
        g_status = status;
    }

    void Log(const char* text)
    {
        char line[300];
        snprintf(line, sizeof(line), "online: %s", text);
        Unboxer::LogLine(line);
    }

    std::uint64_t Hash(const void* data, std::size_t size)
    {
        std::uint64_t hash = 1469598103934665603ull;
        for (std::size_t i = 0; i < size; ++i)
            hash = (hash ^ static_cast<const std::uint8_t*>(data)[i]) * 1099511628211ull;
        return hash;
    }

    bool CallBool(SetIntFn fn, void* self, int config, std::int32_t value)
    {
        __try
        {
            return fn(self, config, value);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    void* CallGetter(GetInterfaceFn getter)
    {
        if (!getter)
            return nullptr;

        __try
        {
            return getter();
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }

    bool ResolveSteam()
    {
        if (g_steam.tried)
            return g_steam.ok;

        g_steam.tried = true;
        HMODULE module = GetModuleHandleA("steam_api64.dll");

        if (!module)
        {
            Log("steam_api64.dll isn't loaded - off");
            return false;
        }

        const auto get = [module](const char* name) { return reinterpret_cast<void*>(GetProcAddress(module, name)); };
        const auto messages = reinterpret_cast<GetInterfaceFn>(get("SteamAPI_SteamNetworkingMessages_SteamAPI_v002"));
        const auto user = reinterpret_cast<GetInterfaceFn>(get("SteamAPI_SteamUser_v023"));
        const auto utils = reinterpret_cast<GetInterfaceFn>(get("SteamAPI_SteamNetworkingUtils_SteamAPI_v004"));
        const auto steamId = reinterpret_cast<SteamIdFn>(get("SteamAPI_ISteamUser_GetSteamID"));
        g_steam.send = reinterpret_cast<SendFn>(get("SteamAPI_ISteamNetworkingMessages_SendMessageToUser"));
        g_steam.receive = reinterpret_cast<ReceiveFn>(get("SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel"));
        g_steam.close = reinterpret_cast<CloseFn>(get("SteamAPI_ISteamNetworkingMessages_CloseSessionWithUser"));
        g_steam.accept = reinterpret_cast<AcceptFn>(get("SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser"));
        g_steam.info = reinterpret_cast<InfoFn>(get("SteamAPI_ISteamNetworkingMessages_GetSessionConnectionInfo"));
        g_steam.setInt = reinterpret_cast<SetIntFn>(get("SteamAPI_ISteamNetworkingUtils_SetGlobalConfigValueInt32"));

        if (!messages || !user || !steamId || !g_steam.send || !g_steam.receive || !g_steam.close)
        {
            Log("Steam's networking functions are missing - off");
            return false;
        }

        __try
        {
            g_steam.messages = messages();
            void* steamUser = user();
            g_steam.me = steamUser ? steamId(steamUser) : 0;
            g_steam.utils = utils ? utils() : nullptr;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            g_steam.messages = nullptr;
        }

        // CS2's own copy of Steam's networking (steamnetworkingsockets.dll - what networksystem.dll runs): other players' P2P
        // connections for CS2 reach that one, not the Steam client's (2026-11-20 friend test through the Steam client's:
        // both hellos "sent", both sessions "connected", nothing ever read on either side). Same interfaces (messages 002,
        // utils 004), so steam_api64's flat functions (vtable calls) work on it too. Both copies are read.
        if (HMODULE game = GetModuleHandleA("steamnetworkingsockets.dll"))
        {
            void* gameMessages = CallGetter(reinterpret_cast<GetInterfaceFn>(GetProcAddress(game, "SteamNetworkingMessages_LibV2")));
            void* gameUtils = CallGetter(reinterpret_cast<GetInterfaceFn>(GetProcAddress(game, "SteamNetworkingUtils_LibV4")));

            if (gameMessages && gameMessages != g_steam.messages)
            {
                g_steam.otherMessages = g_steam.messages;
                g_steam.messages = gameMessages;
                g_steam.otherUtils = g_steam.utils != gameUtils ? g_steam.utils : nullptr;
                g_steam.utils = gameUtils ? gameUtils : g_steam.utils;
                g_steam.inProcess = true;
            }
        }

        g_steam.ok = g_steam.messages && g_steam.me;
        char line[260];
        snprintf(line, sizeof(line), "Steam P2P %s through %s (relay settings %s, session accept %s, session info %s, your SteamID %llu)",
            g_steam.ok ? "ready" : "not available - off", g_steam.inProcess ? "CS2's own networking (the Steam client's read too)" : "the Steam client",
            g_steam.utils && g_steam.setInt ? "found" : "missing", g_steam.accept ? "found" : "missing", g_steam.info ? "found" : "missing",
            static_cast<unsigned long long>(g_steam.me));
        Log(line);
        return g_steam.ok;
    }

    int SendTo(std::uint64_t steamId, const std::vector<std::uint8_t>& packet)
    {
        Identity to{};
        to.type = IDENTITY_STEAMID;
        to.size = 8;
        to.steamId = steamId;

        __try
        {
            return g_steam.send(g_steam.messages, &to, packet.data(), static_cast<std::uint32_t>(packet.size()), SEND_RELIABLE | SEND_RESTART, CHANNEL);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
    }

    // A player in your match asked Steam for a session with you (their hello): accepted. Sending to them accepts it too,
    // but only once ours goes out - this doesn't wait for that.
    void AcceptFrom(std::uint64_t steamId)
    {
        if (!g_steam.accept)
            return;

        Identity who{};
        who.type = IDENTITY_STEAMID;
        who.size = 8;
        who.steamId = steamId;

        __try
        {
            g_steam.accept(g_steam.messages, &who);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    bool ReadSession(const Identity& who, std::uint8_t* info, int& state)
    {
        __try
        {
            state = g_steam.info(g_steam.messages, &who, info, nullptr);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // Steam's session with them: state (STATE_UNREAD if unknown), end reason, Steam's own debug text
    int SessionState(std::uint64_t steamId, int& endReason, char* debug, std::size_t debugSize)
    {
        endReason = 0;
        debug[0] = 0;

        if (!g_steam.info)
            return STATE_UNREAD;

        Identity who{};
        who.type = IDENTITY_STEAMID;
        who.size = 8;
        who.steamId = steamId;
        alignas(8) std::uint8_t info[INFO_SIZE]{};
        int state = STATE_UNREAD;

        if (!ReadSession(who, info, state))
            return STATE_UNREAD;

        endReason = *reinterpret_cast<const int*>(info + INFO_END_REASON);
        snprintf(debug, debugSize, "%.*s", 127, reinterpret_cast<const char*>(info + INFO_END_DEBUG));
        return state;
    }

    const char* StateText(int state)
    {
        switch (state)
        {
        case 0: return "no session";
        case 1: return "connecting";
        case 2: return "finding a route";
        case 3: return "connected";
        case 4: return "closed by them";
        case 5: return "problem on your side";
        case -1: case -2: case -3: return "closing";
        default: return "unknown";
        }
    }

    void CloseWith(std::uint64_t steamId)
    {
        Identity who{};
        who.type = IDENTITY_STEAMID;
        who.size = 8;
        who.steamId = steamId;

        __try
        {
            g_steam.close(g_steam.messages, &who);

            if (g_steam.otherMessages)
                g_steam.close(g_steam.otherMessages, &who);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    // relay only while Online is on: no peer ever learns your IP address (and you never learn theirs)
    void SetRelayOnly(bool on)
    {
        if (!g_steam.utils || !g_steam.setInt || g_iceSet == on)
            return;

        if (g_steam.otherUtils)
            CallBool(g_steam.setInt, g_steam.otherUtils, CONFIG_ICE_ENABLE, on ? ICE_DISABLE : ICE_DEFAULT);

        if (CallBool(g_steam.setInt, g_steam.utils, CONFIG_ICE_ENABLE, on ? ICE_DISABLE : ICE_DEFAULT))
        {
            g_iceSet = on;
            Log(on ? "relay only: no IP address is shared with other players" : "Steam's P2P settings back to its defaults");
        }
    }

    // ours: every equipped Lootline gun skin of the side you're playing (paint only)
    Entry MakeEntry(std::uint8_t kind, std::uint16_t definition, const Config::item_skin_t* skin)
    {
        Entry entry{};
        entry.kind = kind;
        entry.definition = definition;
        entry.statTrak = -1;

        if (skin && skin->enabled && skin->paintKit > 0)
        {
            entry.paintKit = static_cast<std::uint16_t>(std::clamp(skin->paintKit, 0, 65535));
            entry.seed = static_cast<std::uint32_t>((std::max)(skin->seed, 0));
            entry.wear = std::clamp(skin->wear, 0.0f, 1.0f);
            entry.statTrak = skin->statTrakEnabled ? (std::max)(skin->statTrakKills, 0) : -1;
        }

        return entry;
    }

    template <typename Map>
    const Config::item_skin_t* SkinOf(const Map& map, std::uint16_t definition)
    {
        const auto it = map.find(definition);
        return it != map.end() ? &it->second : nullptr;
    }

    // ours: every equipped Lootline gun skin of the side you're playing (paint only), the knife (model + paint), the
    // gloves and the agent (a custom model agent isn't sent: a file the others may not have)
    void BuildPacket()
    {
        const Config::skin_changer_t& loadout = Config::GameLive();
        std::vector<Entry> entries;
        g_mine = {};

        if (Config::skins.enabled)
        {
            for (const auto& [definition, skin] : loadout.weapons)
            {
                if (!skin.enabled || skin.paintKit <= 0 || entries.size() >= MAX_ENTRIES - 3)
                    continue;

                const Entry entry = MakeEntry(KIND_GUN, definition, &skin);
                entries.push_back(entry);
                g_mine.guns[definition] = entry;
            }

            if (loadout.knifeDefinition >= 500)
            {
                g_mine.knife = MakeEntry(KIND_KNIFE, loadout.knifeDefinition, SkinOf(loadout.knives, loadout.knifeDefinition));
                entries.push_back(g_mine.knife);
            }

            const ItemDefinitionInfo* gloves = loadout.gloveDefinition ? Skins::g_ItemSchema.GetItem(loadout.gloveDefinition) : nullptr;

            if (gloves && gloves->isGlove)
            {
                g_mine.gloves = MakeEntry(KIND_GLOVES, loadout.gloveDefinition, SkinOf(loadout.gloves, loadout.gloveDefinition));
                entries.push_back(g_mine.gloves);
            }

            const ItemDefinitionInfo* agent = loadout.agentDefinition ? Skins::g_ItemSchema.GetItem(loadout.agentDefinition) : nullptr;

            if (agent && agent->isAgent && agent->hasUsableAgentModel && loadout.agentModel.empty())
            {
                g_mine.agent = MakeEntry(KIND_AGENT, loadout.agentDefinition, nullptr);
                entries.push_back(g_mine.agent);
            }
        }

        std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.kind != b.kind ? a.kind < b.kind : a.definition < b.definition; });

        Header header{ { 'L', 'O', 'O', 'T' }, VERSION, PACKET_LOADOUT, static_cast<std::uint8_t>(entries.size()), 0 };
        g_packet.resize(sizeof(Header) + entries.size() * sizeof(Entry));
        std::memcpy(g_packet.data(), &header, sizeof(header));
        if (!entries.empty())
            std::memcpy(g_packet.data() + sizeof(Header), entries.data(), entries.size() * sizeof(Entry));

        g_packetHash = Hash(g_packet.data() + sizeof(Header), g_packet.size() - sizeof(Header));
    }

    std::vector<std::uint8_t> WithFlags(std::uint8_t flags)
    {
        std::vector<std::uint8_t> packet = g_packet;
        reinterpret_cast<Header*>(packet.data())->flags = flags;
        return packet;
    }

    void Answer(std::uint64_t steamId, Peer& peer, std::uint8_t flags, ULONGLONG now)
    {
        const int result = SendTo(steamId, WithFlags(flags));
        peer.sentAt = now;

        if (result == RESULT_OK)
            peer.sentHash = g_packetHash;

        if (!(flags & FLAG_ANSWER_ME))
            return;

        // hellos: the first one's result, and every change of it
        if (result != peer.helloResult)
        {
            char line[200];
            snprintf(line, sizeof(line), "hello to %s (SteamID %llu): %s (Steam's result %d)", peer.name.empty() ? "a player" : peer.name.c_str(),
                static_cast<unsigned long long>(steamId), result == RESULT_OK ? "sent" : "NOT sent", result);
            Log(line);
        }

        peer.helloResult = result;

        if (!peer.firstHelloAt)
            peer.firstHelloAt = now;
    }

    // A player here who hasn't answered: Steam's session with them, logged when it changes (a few lines per player)
    void CheckSession(std::uint64_t steamId, Peer& peer, ULONGLONG now)
    {
        if (peer.lootline || !peer.firstHelloAt || now - peer.firstHelloAt < 5000)
            return;

        int endReason = 0;
        char debug[128];
        const int state = SessionState(steamId, endReason, debug, sizeof(debug));

        if (state == peer.state && endReason == peer.endReason)
            return;

        peer.state = state;
        peer.endReason = endReason;

        if (peer.stateLines >= 6)
            return;

        ++peer.stateLines;
        char line[300];
        snprintf(line, sizeof(line), "no answer from %s yet - Steam's session with them: %s (state %d, end reason %d%s%s)",
            peer.name.empty() ? "a player" : peer.name.c_str(), StateText(state), state, endReason, debug[0] ? ", " : "", debug);
        Log(line);
    }

    // the players in the match: their SteamIDs, account ids, names (bots have SteamID 0 and are left out)
    void ScanPlayers()
    {
        const std::uint32_t steamOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("CBasePlayerController->m_steamID")>();
        const std::uint32_t nameOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("CBasePlayerController->m_iszPlayerName")>();

        for (auto& [id, peer] : g_peers)
            peer.here = false;

        if (!steamOffset)
            return;

        std::vector<EntityScan::Found> controllers;
        EntityScan::Collect(1, EntityScan::NETWORKED_LAST, [](const char* designer) { return EntityScan::Named(designer, "cs_player_controller"); },
            controllers);

        for (const EntityScan::Found& found : controllers)
        {
            const auto* controller = static_cast<const std::uint8_t*>(found.entity);
            const std::uint64_t steamId = *reinterpret_cast<const std::uint64_t*>(controller + steamOffset);

            if (steamId == 0 || steamId == g_steam.me || (steamId >> 52) != 0x011)   // a bot / you / not an individual account
                continue;

            Peer& peer = g_peers[steamId];
            peer.here = true;
            peer.account = static_cast<std::uint32_t>(steamId & 0xFFFFFFFFull);

            if (!peer.lootline)
                AcceptFrom(steamId);   // their hello may already wait for us

            if (nameOffset)
            {
                char name[64]{};
                std::memcpy(name, controller + nameOffset, sizeof(name) - 1);
                peer.name = name;
            }
        }
    }

    // a packet in: a Lootline player's loadout (checked: never trusted)
    // null = taken, else why not
    const char* Take(std::uint64_t steamId, const std::uint8_t* data, int size, ULONGLONG now)
    {
        if (!data || size < static_cast<int>(sizeof(Header)))
            return "too short";

        Header header;
        std::memcpy(&header, data, sizeof(header));

        if (std::memcmp(header.magic, "LOOT", 4) != 0)
            return "not a Lootline packet";

        if (header.version != VERSION)
            return "another Lootline Online version";

        if (header.type != PACKET_LOADOUT || header.count > MAX_ENTRIES || size != static_cast<int>(sizeof(Header) + header.count * sizeof(Entry)))
            return "a broken packet";

        Peer& peer = g_peers[steamId];
        const bool firstTime = !peer.lootline;
        peer.lootline = true;
        peer.heardAt = now;
        peer.account = static_cast<std::uint32_t>(steamId & 0xFFFFFFFFull);
        peer.loadout = {};

        for (int i = 0; i < header.count; ++i)
        {
            Entry entry;
            std::memcpy(&entry, data + sizeof(Header) + static_cast<std::size_t>(i) * sizeof(Entry), sizeof(entry));

            if (entry.definition == 0 || entry.paintKit > 20000 || !std::isfinite(entry.wear) || entry.wear < 0.0f || entry.wear > 1.0f ||
                entry.seed > 100000 || entry.statTrak > 9999999 || entry.statTrak < -1)
                continue;

            // only what that item really is: a gun's paint on a gun, a knife on a knife...
            const ItemDefinitionInfo* info = Skins::g_ItemSchema.GetItem(entry.definition);

            if (!info)
                continue;

            if (entry.kind == KIND_GUN && entry.paintKit > 0 && !info->isKnife && !info->isGlove && !info->isAgent)
                peer.loadout.guns[entry.definition] = entry;
            else if (entry.kind == KIND_KNIFE && info->isKnife && entry.definition >= 500)
                peer.loadout.knife = entry;
            else if (entry.kind == KIND_GLOVES && info->isGlove)
                peer.loadout.gloves = entry;
            else if (entry.kind == KIND_AGENT && info->isAgent && info->hasUsableAgentModel && entry.paintKit == 0)
                peer.loadout.agent = entry;
        }

        if (firstTime)
        {
            char line[220];
            snprintf(line, sizeof(line), "%s runs Lootline Online - %d gun skin(s), knife %u, gloves %u, agent %u (0 = none)",
                peer.name.empty() ? "a player" : peer.name.c_str(), static_cast<int>(peer.loadout.guns.size()),
                static_cast<unsigned>(peer.loadout.knife.definition), static_cast<unsigned>(peer.loadout.gloves.definition),
                static_cast<unsigned>(peer.loadout.agent.definition));
            Log(line);
        }

        // a hello from someone we haven't answered lately: ours back right away
        if ((header.flags & FLAG_ANSWER_ME) && (firstTime || now - peer.sentAt > 2000) && !g_packet.empty())
            Answer(steamId, peer, 0, now);

        return nullptr;
    }

    int ReceiveSome(void* from, void** messages, int max)
    {
        __try
        {
            return g_steam.receive(from, CHANNEL, messages, max);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
    }

    bool ReadMessage(void* message, std::uint64_t& from, const std::uint8_t*& data, int& size)
    {
        __try
        {
            const auto* raw = static_cast<const std::uint8_t*>(message);
            const auto* peer = reinterpret_cast<const Identity*>(raw + MSG_PEER);
            from = peer->type == IDENTITY_STEAMID ? peer->steamId : 0;
            data = *reinterpret_cast<const std::uint8_t* const*>(raw + MSG_DATA);
            size = *reinterpret_cast<const int*>(raw + MSG_SIZE);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    bool CopySafe(void* to, const void* from, std::size_t size)
    {
        __try
        {
            std::memcpy(to, from, size);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    void ReleaseMessage(void* message)
    {
        __try
        {
            if (auto release = *reinterpret_cast<ReleaseFn*>(static_cast<std::uint8_t*>(message) + MSG_RELEASE))
                release(message);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    int g_messageLines = 0;

    // one copy of Steam's networking: its messages on our channel
    void ReceiveFrom(void* source, const char* sourceName, ULONGLONG now)
    {
        void* messages[32];

        for (int round = 0; round < 4; ++round)
        {
            const int count = ReceiveSome(source, messages, 32);

            for (int i = 0; i < count; ++i)
            {
                std::uint64_t from = 0;
                const std::uint8_t* data = nullptr;
                int size = 0;
                const char* why = "unreadable";

                if (ReadMessage(messages[i], from, data, size) && from && from != g_steam.me && size > 0 && size <= 4096)
                {
                    // copied first: the message is released right after
                    std::vector<std::uint8_t> copy(static_cast<std::size_t>(size));
                    why = CopySafe(copy.data(), data, static_cast<std::size_t>(size)) ? Take(from, copy.data(), size, now) : "unreadable";
                }

                // the first few messages in: from whom, through which copy, taken or why not
                if (g_messageLines < 8)
                {
                    ++g_messageLines;
                    char line[200];
                    snprintf(line, sizeof(line), "message in through %s from SteamID %llu: %d bytes - %s", sourceName,
                        static_cast<unsigned long long>(from), size, why ? why : "taken");
                    Log(line);
                }

                ReleaseMessage(messages[i]);
            }

            if (count < 32)
                break;
        }
    }

    void Receive(ULONGLONG now)
    {
        ReceiveFrom(g_steam.messages, g_steam.inProcess ? "CS2's networking" : "the Steam client", now);

        if (g_steam.otherMessages)
            ReceiveFrom(g_steam.otherMessages, "the Steam client", now);
    }

    // ours out: a hello to every player here (once, then every 30 s), ours to Lootline players when it changes / every 15 s
    void SendDue(ULONGLONG now)
    {
        if (g_packet.empty())
            return;

        for (auto& [steamId, peer] : g_peers)
        {
            if (!peer.here)
                continue;

            if (!peer.lootline)
            {
                if (peer.sentAt == 0 || now - peer.sentAt >= 30000)
                    Answer(steamId, peer, FLAG_ANSWER_ME, now);
            }
            else if (peer.sentHash != g_packetHash || now - peer.sentAt >= 15000)
            {
                Answer(steamId, peer, 0, now);
            }
        }
    }

    C_EconItemView* ItemOf(C_CSWeaponBase* weapon)
    {
        C_AttributeContainer* attributes = weapon ? weapon->m_AttributeManager() : nullptr;
        return attributes ? attributes->m_Item() : nullptr;
    }

    // a player controller's Lootline looks: a Lootline player's, yours on a bot ("My skins on bots"), null: none
    const Loadout* LoadoutOfController(const std::uint8_t* controller, bool bots)
    {
        const std::uint32_t steamOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("CBasePlayerController->m_steamID")>();

        if (!controller || !steamOffset)
            return nullptr;

        const std::uint64_t steamId = *reinterpret_cast<const std::uint64_t*>(controller + steamOffset);

        if (steamId == 0)
            return bots && !g_mine.Empty() ? &g_mine : nullptr;

        if (steamId == g_steam.me)
            return nullptr;

        const auto it = g_peers.find(steamId);
        return it != g_peers.end() && it->second.lootline && !it->second.loadout.Empty() ? &it->second.loadout : nullptr;
    }

    // whose looks go on this gun / knife: the player holding it, or (dropped) its first owner. null: none of ours.
    const Loadout* SkinsFor(C_CSWeaponBase* weapon, C_CSPlayerPawn* localPawn, const std::unordered_map<std::uint32_t, const Peer*>& byAccount, bool bots)
    {
        const std::uint32_t ownerOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("C_EconEntity->m_OriginalOwnerXuidLow")>();
        const std::uint32_t mine = static_cast<std::uint32_t>(g_steam.me & 0xFFFFFFFFull);

        C_BaseEntity* holder = I::GameEntity->Instance->Get<C_BaseEntity>(weapon->m_hOwnerEntity());

        if (holder)
        {
            if (holder == localPawn)
                return nullptr;   // in your hands: the skin changer's (yours) or the gun's own

            auto* pawn = static_cast<C_CSPlayerPawn*>(holder);
            return LoadoutOfController(reinterpret_cast<const std::uint8_t*>(I::GameEntity->Instance->Get<C_BaseEntity>(pawn->m_hController())), bots);
        }

        // on the ground: its first owner's skins (not yours: the skin changer keeps those)
        if (!ownerOffset)
            return nullptr;

        const std::uint32_t owner = *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::uint8_t*>(weapon) + ownerOffset);

        if (owner == 0 || owner == mine)
            return nullptr;

        const auto it = byAccount.find(owner);
        return it != byAccount.end() ? &it->second->loadout : nullptr;
    }

    // ── their knife: model + paint ──
    struct KnifeOriginal
    {
        std::uint16_t definition = 0;
        std::uint32_t subclass = 0;
        int quality = 0;
    };

    std::unordered_map<std::uintptr_t, KnifeOriginal> g_knives;   // knives we made into another one -> what they were

    // You spectate someone in first person (their inspect too): CS2 draws a first-person copy of their gun, made when you
    // start watching - after we painted the gun, so without our paint. Its handle when we last painted it, per gun.
    std::unordered_map<std::uintptr_t, std::uint32_t> g_hudPainted;

    // a first-person copy there now that we haven't painted (only looked for while you're dead: you can't watch then)
    bool HudCopyNew(C_CSWeaponBase* weapon, C_CSPlayerPawn* localPawn, std::uintptr_t key, bool spectating, std::uint32_t& handle)
    {
        handle = 0xFFFFFFFFu;

        if (!spectating)
            return false;

        C_BaseEntity* hud = SkinApplication::HudWeaponOf(weapon, localPawn);

        if (!hud)
            return false;

        handle = SkinApplication::HandleOfEntity(hud);
        const auto it = g_hudPainted.find(key);
        return it == g_hudPainted.end() || it->second != handle;
    }

    Config::item_skin_t ConfigOf(const Entry& entry)
    {
        Config::item_skin_t config{};
        config.enabled = true;
        config.paintKit = entry.paintKit;
        config.seed = static_cast<int>(entry.seed);
        config.wear = (std::max)(entry.wear, 0.0001f);
        config.statTrakEnabled = entry.statTrak >= 0;
        config.statTrakReal = false;
        config.statTrakKills = (std::max)(entry.statTrak, 0);
        return config;
    }

    void KnifeOn(C_CSWeaponBase* weapon, C_EconItemView* item, const Loadout* loadout, C_CSPlayerPawn* localPawn, std::uintptr_t key, bool spectating,
        int& budget)
    {
        const Entry* knife = loadout && loadout->knife.definition ? &loadout->knife : nullptr;
        const auto original = g_knives.find(key);
        const auto appliedIt = g_applied.find(key);

        if (!knife)
        {
            // ours on it before (they took it off / left / Online is off): its own knife back, paint then model
            if ((original != g_knives.end() || appliedIt != g_applied.end()) && budget-- > 0)
            {
                if (weapon->m_nFallbackPaintKit() > 0)
                    SkinApplication::ApplyDefault(weapon, item, localPawn, SkinApplication::ItemKind::Knife);

                if (original != g_knives.end())
                {
                    KnifeModelChanger::Restore(weapon, item, original->second.definition, original->second.subclass, original->second.quality);
                    g_knives.erase(original);
                }

                if (appliedIt != g_applied.end())
                    g_applied.erase(appliedIt);
            }
            return;
        }

        // the model first (their knife), the paint on the next tick
        if (item->m_iItemDefinitionIndex() != knife->definition)
        {
            if (!KnifeModelChanger::IsKnifeDefinition(item->m_iItemDefinitionIndex()) || budget-- <= 0)
                return;

            if (original == g_knives.end())
                g_knives[key] = { item->m_iItemDefinitionIndex(), static_cast<std::uint32_t>(weapon->m_nSubclassID()), item->m_iEntityQuality() };

            if (KnifeModelChanger::Apply(weapon, item, knife->definition) && appliedIt != g_applied.end())
                g_applied.erase(appliedIt);
            return;
        }

        if (knife->paintKit == 0)
        {
            // a vanilla knife: one we painted before goes plain
            if (appliedIt != g_applied.end() && budget-- > 0)
            {
                SkinApplication::ApplyDefault(weapon, item, localPawn, SkinApplication::ItemKind::Knife);
                g_applied.erase(appliedIt);
            }
            return;
        }

        const Config::item_skin_t config = ConfigOf(*knife);
        const std::uint64_t hash = Hash(knife, sizeof(*knife));
        std::uint32_t hud = 0xFFFFFFFFu;
        const bool hudNew = HudCopyNew(weapon, localPawn, key, spectating, hud);

        if (appliedIt != g_applied.end() && appliedIt->second == hash && !hudNew &&
            !SkinApplication::NeedsUpdate(weapon, item, config, false, SkinApplication::ItemKind::Knife))
            return;

        if (budget-- <= 0)
            return;

        SkinApplication::Apply(weapon, item, config, localPawn, SkinApplication::ItemKind::Knife);
        g_applied[key] = hash;

        if (hudNew)
            g_hudPainted[key] = hud;
    }

    // their skins on their guns and knives, a few per tick (each one builds a skin material)
    void ApplyAll(C_CSPlayerPawn* localPawn, bool clearAll)
    {
        if (!localPawn || !I::GameEntity || !I::GameEntity->Instance)
            return;

        const bool bots = !clearAll && Config::menu.onlineBots;
        std::unordered_map<std::uint32_t, const Peer*> byAccount;

        if (!clearAll)
            for (const auto& [id, peer] : g_peers)
                if (peer.lootline && !peer.loadout.Empty())
                    byAccount[peer.account] = &peer;

        std::vector<EntityScan::Found> weapons;
        EntityScan::Collect(1, EntityScan::NETWORKED_LAST, [](const char* designer) { return designer && std::strncmp(designer, "weapon_", 7) == 0; },
            weapons);

        std::unordered_set<std::uintptr_t> seen;
        int budget = 6;
        const bool spectating = !clearAll && localPawn->m_iHealth() <= 0;

        for (const EntityScan::Found& found : weapons)
        {
            auto* weapon = static_cast<C_CSWeaponBase*>(found.entity);
            C_EconItemView* item = ItemOf(weapon);
            const std::uintptr_t key = reinterpret_cast<std::uintptr_t>(weapon);

            if (!item)
                continue;

            seen.insert(key);
            const std::uint16_t definition = item->m_iItemDefinitionIndex();
            const ItemDefinitionInfo* info = Skins::g_ItemSchema.GetItem(definition);

            if (!info)
                continue;

            const Loadout* loadout = clearAll ? nullptr : SkinsFor(weapon, localPawn, byAccount, bots);

            if (info->isKnife)
            {
                KnifeOn(weapon, item, loadout, localPawn, key, spectating, budget);
                continue;
            }

            const auto entryIt = loadout ? loadout->guns.find(definition) : decltype(loadout->guns.end()){};
            const bool has = loadout && entryIt != loadout->guns.end();
            const auto appliedIt = g_applied.find(key);

            if (!has)
            {
                // ours on it before (they took that skin off / left / Online is off): its own look back
                if (appliedIt != g_applied.end() && budget-- > 0)
                {
                    SkinApplication::ApplyDefault(weapon, item, localPawn, SkinApplication::ItemKind::Weapon);
                    g_applied.erase(appliedIt);
                }
                continue;
            }

            const Entry& entry = entryIt->second;
            const Config::item_skin_t config = ConfigOf(entry);
            const std::uint64_t hash = Hash(&entry, sizeof(entry));
            std::uint32_t hud = 0xFFFFFFFFu;
            const bool hudNew = HudCopyNew(weapon, localPawn, key, spectating, hud);

            if (appliedIt != g_applied.end() && appliedIt->second == hash && !hudNew &&
                !SkinApplication::NeedsUpdate(weapon, item, config, false, SkinApplication::ItemKind::Weapon))
                continue;

            if (budget-- <= 0)
                continue;

            SkinApplication::Apply(weapon, item, config, localPawn, SkinApplication::ItemKind::Weapon);
            g_applied[key] = hash;

            if (hudNew)
                g_hudPainted[key] = hud;
        }

        for (auto it = g_applied.begin(); it != g_applied.end();)
            it = seen.count(it->first) ? std::next(it) : g_applied.erase(it);

        for (auto it = g_knives.begin(); it != g_knives.end();)
            it = seen.count(it->first) ? std::next(it) : g_knives.erase(it);

        for (auto it = g_hudPainted.begin(); it != g_hudPainted.end();)
            it = seen.count(it->first) && g_applied.count(it->first) ? std::next(it) : g_hudPainted.erase(it);
    }

    // ── their gloves and agent, on their bodies ──
    struct PawnLook
    {
        bool seen = false;
        float spawnTime = -1.0f;
        std::uint64_t glovesHash = 0;   // the gloves we put on (0: none)
        int gloveRepeats = 0;           // put on again on the next ticks too (a spawn / a change: the game's rebuild can miss one)
        std::uint16_t agent = 0;        // the agent we put on (0: none)
        std::string ownModel;           // their own model under ours
        int agentTries = 0;             // this spawn
        std::uint16_t failedAgent = 0;  // came out as the ERROR model: left alone
    };

    std::unordered_map<std::uintptr_t, PawnLook> g_pawns;

    bool IsErrorModel(const std::string& model)
    {
        return model == "models/dev/error.vmdl" || model.ends_with("/error.vmdl");
    }

    void GlovesOn(C_CSPlayerPawn* pawn, PawnLook& look, const Loadout* loadout, int& budget)
    {
        C_EconItemView* item = pawn->m_EconGloves();

        if (!item)
            return;

        const Entry* gloves = loadout && loadout->gloves.definition ? &loadout->gloves : nullptr;

        if (!gloves)
        {
            // ours on them before: their side's default gloves (their own aren't known any more)
            if (look.glovesHash && budget-- > 0)
            {
                GloveChanger::ApplyTo(pawn, 0, 0, 0, 0.0f);
                look.glovesHash = 0;
            }
            return;
        }

        const std::uint64_t hash = Hash(gloves, sizeof(*gloves));
        const bool gone = item->m_iItemDefinitionIndex() != gloves->definition || !item->m_bInitialized();   // the game put theirs back

        if (hash == look.glovesHash && !gone && look.gloveRepeats <= 0)
            return;

        if (budget-- <= 0)
            return;

        if (!GloveChanger::ApplyTo(pawn, gloves->definition, gloves->paintKit, static_cast<int>(gloves->seed), gloves->wear))
            return;

        look.gloveRepeats = hash != look.glovesHash || gone ? 2 : look.gloveRepeats - 1;
        look.glovesHash = hash;
    }

    void AgentOn(C_CSPlayerPawn* pawn, PawnLook& look, const Loadout* loadout, int& budget)
    {
        const char* nowName = SkinChanger::ModelNameOf(pawn);
        const std::string current = nowName ? nowName : "";
        const ItemDefinitionInfo* agent = loadout && loadout->agent.definition ? Skins::g_ItemSchema.GetItem(loadout->agent.definition) : nullptr;
        const Team team = pawn->getTeam();

        // only an agent of their side (a T agent never on a CT), and not one that failed
        if (agent && (!agent->isAgent || !agent->hasUsableAgentModel || agent->modelName.empty() || loadout->agent.definition == look.failedAgent ||
            !((team == Team::T && agent->isTerroristAgent) || (team == Team::CT && agent->isCounterTerroristAgent))))
            agent = nullptr;

        if (!agent)
        {
            // ours on them before: their own model back
            if (look.agent && !look.ownModel.empty() && current != look.ownModel && budget-- > 0)
                SkinChanger::SetPlayerModel(pawn, look.ownModel.c_str());

            look.agent = 0;
            return;
        }

        if (current == agent->modelName)
        {
            look.agent = loadout->agent.definition;
            return;
        }

        // the game put another model on (a spawn, their own): that's theirs
        if (look.agentTries >= 3 || budget-- <= 0)
            return;

        if (!current.empty() && !IsErrorModel(current))
            look.ownModel = current;

        ++look.agentTries;

        if (SkinChanger::SetPlayerModel(pawn, agent->modelName.c_str()))
        {
            look.agent = loadout->agent.definition;
            return;
        }

        // not loadable: their model back, this agent left alone
        if (!look.ownModel.empty())
            SkinChanger::SetPlayerModel(pawn, look.ownModel.c_str());

        look.failedAgent = loadout->agent.definition;

        char line[200];
        snprintf(line, sizeof(line), "agent %u (%s) didn't load on another player - left as it is", static_cast<unsigned>(look.failedAgent),
            agent->modelName.c_str());
        Log(line);
    }

    void ApplyPawns(C_CSPlayerPawn* localPawn, bool clearAll)
    {
        const std::uint32_t pawnOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("CCSPlayerController->m_hPlayerPawn")>();

        if (!pawnOffset || !I::GameEntity || !I::GameEntity->Instance)
            return;

        const bool bots = !clearAll && Config::menu.onlineBots;
        std::vector<EntityScan::Found> controllers;
        EntityScan::Collect(1, EntityScan::NETWORKED_LAST, [](const char* designer) { return EntityScan::Named(designer, "cs_player_controller"); },
            controllers);

        for (auto& [key, look] : g_pawns)
            look.seen = false;

        int budget = 3;   // model / glove rebuilds per tick

        for (const EntityScan::Found& found : controllers)
        {
            const auto* controller = static_cast<const std::uint8_t*>(found.entity);
            const CBaseHandle handle = *reinterpret_cast<const CBaseHandle*>(controller + pawnOffset);
            auto* pawn = handle.valid() ? I::GameEntity->Instance->Get<C_CSPlayerPawn>(handle) : nullptr;

            if (!pawn || pawn == localPawn)
                continue;

            const std::uintptr_t key = reinterpret_cast<std::uintptr_t>(pawn);
            const Loadout* loadout = clearAll ? nullptr : LoadoutOfController(controller, bots);

            if (!loadout && !g_pawns.contains(key))
                continue;   // nothing of ours on them, nothing to undo

            PawnLook& look = g_pawns[key];
            look.seen = true;

            if (pawn->m_iHealth() <= 0)
                continue;   // dead: the body stays as it is

            const float spawnTime = pawn->m_flLastSpawnTimeIndex();

            if (spawnTime != look.spawnTime)
            {
                look.spawnTime = spawnTime;
                look.agentTries = 0;
                look.gloveRepeats = look.glovesHash ? 2 : 0;
            }

            GlovesOn(pawn, look, loadout, budget);
            AgentOn(pawn, look, loadout, budget);
        }

        for (auto it = g_pawns.begin(); it != g_pawns.end();)
        {
            const bool keep = it->second.seen && (!clearAll || it->second.glovesHash || it->second.agent);
            it = keep ? std::next(it) : g_pawns.erase(it);
        }
    }

    void PublishView(ULONGLONG now)
    {
        std::vector<Online::PeerView> view;

        for (const auto& [id, peer] : g_peers)
        {
            if (!peer.here && !peer.lootline)
                continue;

            Online::PeerView row;
            row.name = peer.name.empty() ? "(player)" : peer.name;
            row.lootline = peer.lootline;
            row.skins = static_cast<int>(peer.loadout.guns.size());
            row.knife = peer.loadout.knife.definition != 0;
            row.gloves = peer.loadout.gloves.definition != 0;
            row.agent = peer.loadout.agent.definition != 0;
            row.secondsAgo = peer.heardAt ? static_cast<int>((now - peer.heardAt) / 1000) : -1;

            if (!peer.lootline && peer.helloResult && peer.helloResult != RESULT_OK)
                row.steam = "our hello wasn't sent";
            else if (!peer.lootline && peer.state != STATE_UNREAD)
                row.steam = StateText(peer.state);
            view.push_back(std::move(row));
        }

        std::sort(view.begin(), view.end(), [](const Online::PeerView& a, const Online::PeerView& b) { return a.lootline > b.lootline; });

        const std::lock_guard lock(g_viewMutex);
        g_view = std::move(view);
    }

    void Stop(C_CSPlayerPawn* localPawn)
    {
        for (const auto& [id, peer] : g_peers)
            if (peer.lootline)
                CloseWith(id);

        ApplyAll(localPawn, true);   // their guns' and knives' own looks back
        ApplyPawns(localPawn, true);
        g_peers.clear();
        SetRelayOnly(false);
        g_active = false;
        Log("off");
    }
}

void Online::Tick(C_CSPlayerPawn* localPawn, bool inMatch)
{
    const bool on = Config::menu.onlineOn;
    const ULONGLONG now = GetTickCount64();

    if (!on)
    {
        if (g_active)
            Stop(localPawn);
        else if ((!g_applied.empty() || !g_knives.empty() || !g_pawns.empty()) && inMatch)
        {
            ApplyAll(localPawn, true);
            ApplyPawns(localPawn, true);
        }

        SetStatus("Off");
        return;
    }

    const bool steam = ResolveSteam();

    if (!g_active && steam)
    {
        g_active = true;
        SetRelayOnly(true);
        Log("on");
    }

    if (!inMatch || !localPawn)
    {
        for (auto& [id, peer] : g_peers)
            peer.here = false;

        if (steam)
            Receive(now);

        SetStatus(steam ? "On - waiting for a match" : "Steam P2P isn't available");
        return;
    }

    if (now >= g_nextScan)
    {
        g_nextScan = now + 1000;
        BuildPacket();

        if (steam)
        {
            ScanPlayers();

            for (auto& [id, peer] : g_peers)
                if (peer.here)
                    CheckSession(id, peer, now);
        }
    }

    if (steam)
    {
        Receive(now);
        SendDue(now);
    }

    if (now >= g_nextApply)
    {
        g_nextApply = now + 250;
        ApplyAll(localPawn, false);
        ApplyPawns(localPawn, false);
    }

    if (now >= g_nextView)
    {
        g_nextView = now + 500;
        PublishView(now);

        int lootline = 0, here = 0;
        for (const auto& [id, peer] : g_peers)
        {
            here += peer.here;
            lootline += peer.here && peer.lootline;
        }

        char text[160];
        if (steam)
            snprintf(text, sizeof(text), "On - %d player(s) here, %d with Lootline", here, lootline);
        else
            snprintf(text, sizeof(text), "Steam P2P isn't available - only \"My skins on bots\" works");
        SetStatus(text);
    }
}

void Online::Shutdown()
{
    if (g_steam.ok)
        for (const auto& [id, peer] : g_peers)
            if (peer.lootline)
                CloseWith(id);

    SetRelayOnly(false);
}

std::vector<Online::PeerView> Online::Peers()
{
    const std::lock_guard lock(g_viewMutex);
    return g_view;
}

std::string Online::Status()
{
    const std::lock_guard lock(g_viewMutex);
    return g_status;
}

#endif   // LOOTLINE_ONLINE
