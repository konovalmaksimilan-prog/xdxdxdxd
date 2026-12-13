#include "profile.h"

#include <Windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include "../unboxer/game_inventory.h"
#include "../unboxer/unboxer.h"
#include "../../interfaces/interfaces.h"
#include "../../utils/schema/schema.h"

#include <cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h>

namespace
{
    std::mutex g_mutex;
    Config::profile_t g_settings;     // what the hooks answer with (Publish)
    std::uint64_t g_revision = 0;     // every change
    ULONGLONG g_changedAt = 0;
    std::uint64_t g_toldRevision = 0; // main thread: the change the main menu was last told about

    // CS2's rank types (MyPersonaAPI.GetPipRankCount's names -> the controller's m_iCompetitiveRankType)
    constexpr int RANK_TYPE_WINGMAN = 7;
    constexpr int RANK_TYPE_PREMIER = 11;
    constexpr int RANK_TYPE_COMPETITIVE = 12;

    // your SteamID's low half is your account id
    bool IsMe(const char* xuid)
    {
        const std::uint32_t account = GameInv::AccountId();
        return account && xuid && *xuid && static_cast<std::uint32_t>(_strtoui64(xuid, nullptr, 10) & 0xFFFFFFFFull) == account;
    }

    // the controller's fields (schema: they move with updates)
    template <std::uint32_t Hash>
    void Write(void* controller, int value)
    {
        if (const std::uint32_t offset = SchemaFinder::GetCached<Hash>())
            *reinterpret_cast<int*>(static_cast<std::uint8_t*>(controller) + offset) = value;
    }

    // What goes on your scoreboard line (-1: leave the game's)
    struct Scoreboard
    {
        int competitive[2] = { -1, -1 };   // rank, wins
        int wingman[2] = { -1, -1 };
        int premier[2] = { -1, -1 };
        int level = -1;
        int leader = -1, teacher = -1, friendly = -1;
        int xpTrail = -1;
    };

    // the rank for the match's own rank type (the server sets it: competitive / wingman / Premier) and the rest
    void WriteController(void* controller, const Scoreboard& s)
    {
        __try
        {
            const std::uint32_t typeOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("CCSPlayerController->m_iCompetitiveRankType")>();
            const int type = typeOffset ? *(static_cast<std::int8_t*>(controller) + typeOffset) : 0;
            const int* rank = type == RANK_TYPE_COMPETITIVE ? s.competitive : type == RANK_TYPE_WINGMAN ? s.wingman :
                type == RANK_TYPE_PREMIER ? s.premier : nullptr;

            if (rank && rank[0] >= 0)
            {
                Write<hash_32_fnv1a_const("CCSPlayerController->m_iCompetitiveRanking")>(controller, rank[0]);
                Write<hash_32_fnv1a_const("CCSPlayerController->m_iCompetitiveWins")>(controller, rank[1]);
            }

            if (s.level >= 0)
                Write<hash_32_fnv1a_const("CCSPlayerController->m_nPersonaDataPublicLevel")>(controller, s.level);

            if (s.leader >= 0)
            {
                Write<hash_32_fnv1a_const("CCSPlayerController->m_nPersonaDataPublicCommendsLeader")>(controller, s.leader);
                Write<hash_32_fnv1a_const("CCSPlayerController->m_nPersonaDataPublicCommendsTeacher")>(controller, s.teacher);
                Write<hash_32_fnv1a_const("CCSPlayerController->m_nPersonaDataPublicCommendsFriendly")>(controller, s.friendly);
            }

            if (s.xpTrail >= 0)
                Write<hash_32_fnv1a_const("CCSPlayerController->m_nPersonaDataXpTrailLevel")>(controller, s.xpTrail);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }
}

void Profile::Publish(const Config::profile_t& settings)
{
    std::lock_guard lock(g_mutex);

    if (settings == g_settings)
        return;

    g_settings = settings;
    ++g_revision;
    g_changedAt = GetTickCount64();
}

bool Profile::Rank(const char* type, int& out)
{
    if (!type)
        return false;

    std::lock_guard lock(g_mutex);
    const Config::profile_t& p = g_settings;

    if (!p.enabled)
        return false;

    if (p.competitive && std::strcmp(type, "Competitive") == 0)
        out = p.competitiveRank;
    else if (p.wingman && std::strcmp(type, "Wingman") == 0)
        out = p.wingmanRank;
    else if (p.premier && std::strcmp(type, "Premier") == 0)
        out = p.premierRating;
    else
        return false;

    return true;
}

bool Profile::Wins(const char* type, int& out)
{
    if (!type)
        return false;

    std::lock_guard lock(g_mutex);
    const Config::profile_t& p = g_settings;

    if (!p.enabled)
        return false;

    if (p.competitive && std::strcmp(type, "Competitive") == 0)
        out = p.competitiveWins;
    else if (p.wingman && std::strcmp(type, "Wingman") == 0)
        out = p.wingmanWins;
    else if (p.premier && std::strcmp(type, "Premier") == 0)
        out = p.premierWins;
    else
        return false;

    return true;
}

const char* Profile::ShownRankType(const char* xuid, const char* gameType)
{
    std::lock_guard lock(g_mutex);
    const Config::profile_t& p = g_settings;

    if (!p.enabled || !IsMe(xuid))
        return nullptr;

    const auto set = [&](const char* type)
    {
        return (p.premier && std::strcmp(type, "Premier") == 0) || (p.competitive && std::strcmp(type, "Competitive") == 0) ||
            (p.wingman && std::strcmp(type, "Wingman") == 0);
    };

    if (gameType && *gameType && set(gameType))
        return gameType;

    return p.premier ? "Premier" : p.competitive ? "Competitive" : p.wingman ? "Wingman" : nullptr;
}

bool Profile::Level(const char* xuid, int& out)
{
    std::lock_guard lock(g_mutex);

    if (!g_settings.enabled || !g_settings.level || !IsMe(xuid))
        return false;

    out = g_settings.xpLevel;
    return true;
}

bool Profile::Xp(const char* xuid, int& out)
{
    std::lock_guard lock(g_mutex);

    if (!g_settings.enabled || !g_settings.level || !IsMe(xuid))
        return false;

    out = g_settings.xp;
    return true;
}

bool Profile::Commends(const char* xuid, const char* key, int& out)
{
    std::lock_guard lock(g_mutex);
    const Config::profile_t& p = g_settings;

    if (!p.enabled || !p.commends || !key || !IsMe(xuid))
        return false;

    if (std::strcmp(key, "friendly") == 0)
        out = p.friendly;
    else if (std::strcmp(key, "teaching") == 0)
        out = p.teacher;
    else if (std::strcmp(key, "leader") == 0)
        out = p.leader;
    else
        return false;

    return true;
}

bool Profile::XpTrail(const char* xuid, int& out)
{
    std::lock_guard lock(g_mutex);

    if (!g_settings.enabled || !g_settings.weekStreak || !IsMe(xuid))
        return false;

    out = g_settings.xpTrail;
    return true;
}

bool Profile::MedalCount(const char* xuid, int& out)
{
    std::lock_guard lock(g_mutex);

    if (!g_settings.enabled || !g_settings.medals || !IsMe(xuid))
        return false;

    out = static_cast<int>(g_settings.medalList.size());
    return true;
}

bool Profile::MedalAt(const char* xuid, int index, int& out)
{
    std::lock_guard lock(g_mutex);

    if (!g_settings.enabled || !g_settings.medals || !IsMe(xuid))
        return false;

    out = index >= 0 && index < static_cast<int>(g_settings.medalList.size()) ? g_settings.medalList[index] : 0;
    return true;
}

bool Profile::MedalFeatured(const char* xuid, int& out)
{
    std::lock_guard lock(g_mutex);

    if (!g_settings.enabled || !g_settings.medals || !IsMe(xuid))
        return false;

    out = g_settings.medalList.empty() ? 0 : g_settings.medalList.front();
    return true;
}

void Profile::GameTick()
{
    Config::profile_t p;
    std::uint64_t revision = 0;
    ULONGLONG changedAt = 0;
    {
        std::lock_guard lock(g_mutex);
        p = g_settings;
        revision = g_revision;
        changedAt = g_changedAt;
    }

    // the main menu redraws your card (ranks, level, commends, medals) once a change settled - a slider being dragged:
    // when it stops. Off counts too: back to the real ones.
    if (revision != g_toldRevision && GetTickCount64() - changedAt > 400)
    {
        const std::uint32_t account = GameInv::AccountId();
        // ... and the small card by your agent (mainmenu rebuilds the lobby's cards on PartyList_RebuildPartyList)
        char script[448];
        snprintf(script, sizeof(script),
            "$.DispatchEvent('PanoramaComponent_MyPersona_PipRankUpdate');"
            "$.DispatchEvent('PanoramaComponent_FriendsList_ProfileUpdated', '%llu');"
            "$.DispatchEvent('PanoramaComponent_MyPersona_InventoryUpdated');"
            "$.DispatchEvent('PanoramaComponent_PartyList_RebuildPartyList');",
            76561197960265728ull + account);

        if (!account || Unboxer::RunMenuScript(script))
            g_toldRevision = revision;
    }

    if (!p.enabled)
        return;

    // a match: your own line on the scoreboard - the server sends the real numbers now and then, these go on top every tick
    C_CSPlayerPawn* pawn = I::GetLocalPawn();
    void* controller = pawn && I::GameEntity && I::GameEntity->Instance ? I::GameEntity->Instance->Get<C_BaseEntity>(pawn->m_hController()) : nullptr;

    if (!controller)
        return;

    Scoreboard s;
    if (p.competitive)
        s.competitive[0] = p.competitiveRank, s.competitive[1] = p.competitiveWins;
    if (p.wingman)
        s.wingman[0] = p.wingmanRank, s.wingman[1] = p.wingmanWins;
    if (p.premier)
        s.premier[0] = p.premierRating, s.premier[1] = p.premierWins;
    if (p.level)
        s.level = p.xpLevel;
    if (p.commends)
        s.leader = p.leader, s.teacher = p.teacher, s.friendly = p.friendly;
    if (p.weekStreak)
        s.xpTrail = p.xpTrail;

    WriteController(controller, s);
}
