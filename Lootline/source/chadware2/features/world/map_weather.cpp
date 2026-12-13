#include "map_weather.h"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../../utils/entity_scan.h"
#include "../unboxer/unboxer.h"
#include "../../config/config.h"
#include "../../interfaces/interfaces.h"
#include "../../utils/memory/patternscan/patternscan.h"
#include "../../utils/schema/schema.h"
#include "../../../patterns.h"

#include <cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h>

// CMapInfo's spawn (client.dll, 1.41.9.8 @ +0xD2943A) - one block per setting, the same three steps each time:
//   manager = [rip + x]; world = FindWorld([rip + y], entity->identity->worldGroup); manager->vtable[slot](world, value)
// The manager is worldrenderer.dll's CWorldRendererMgr ("WorldRendererMgr001"): slots 0x1B8 rain stopped by roofs (bool),
// 0x1C8 frost (bool: the world goes into / out of its frosty list), 0x1D0 "is there frost" (FrostUpdateState asks it),
// 0x1D8 (rain, ripple strength, ripple direction, wetness, drying), 0x1E0 reads those back. The MapInfoWeather match
// gives all of it; the entity's own fields (m_bRainTraceToSkyEnabled 0x619, m_bFrostEnabled 0x630 ...) too.
namespace
{
    // where each piece sits in the MapInfoWeather match
    constexpr int AT_MANAGER = 0x03;            // mov rax, [rip + manager]
    constexpr int AT_IDENTITY = 0x0A;           // mov rdx, [rsi + 0x10]: entity -> its identity
    constexpr int AT_RAIN_TRACE = 0x0E;         // movzx ebx, byte [rsi + m_bRainTraceToSkyEnabled]
    constexpr int AT_WORLD_GROUP = 0x17;        // mov edx, [rdx + 0x38]: identity -> world group
    constexpr int AT_SET_RAIN_TRACE = 0x1B;     // mov rdi, [rcx + slot]
    constexpr int AT_WORLDS = 0x22;             // mov rcx, [rip + worlds]
    constexpr int AT_FIND_WORLD = 0x27;         // call FindWorld
    constexpr int AT_FROST = 0x49;
    constexpr int AT_SET_FROST = 0x56;
    constexpr int AT_DRYING = 0x85;
    constexpr int AT_WETNESS = 0x8D;
    constexpr int AT_RIPPLE_DIRECTION = 0x9C;
    constexpr int AT_RIPPLE_STRENGTH = 0xA5;
    constexpr int AT_SET_WEATHER = 0xAC;
    constexpr int AT_RAIN = 0xBC;

    using FindWorldFn = void* (__fastcall*)(void* worlds, int worldGroup);
    using SetBoolFn = void(__fastcall*)(void* manager, void* world, bool value);
    using SetWeatherFn = void(__fastcall*)(void* manager, void* world, float rain, float rippleStrength, float rippleDirection,
        float wetness, float drying);
    using IsOutdoorsFn = bool(__fastcall*)(void* entity, const float* position);

    struct Fields
    {
        int rainTrace = 0, frost = 0, rain = 0, rippleStrength = 0, rippleDirection = 0, wetness = 0, drying = 0;
    };

    struct Values
    {
        bool rainTrace = false;
        bool frost = false;
        float rain = 0.0f, rippleStrength = 0.0f, rippleDirection = 0.0f, wetness = 0.0f, drying = 0.0f;

        bool operator==(const Values&) const = default;
    };

    bool g_resolved = false;
    bool g_available = false;
    bool g_frostHook = false;
    void** g_manager = nullptr;     // the global holding the weather manager
    void** g_worlds = nullptr;      // the global FindWorld takes
    FindWorldFn g_findWorld = nullptr;
    IsOutdoorsFn g_isOutdoors = nullptr;
    std::int32_t g_slotRainTrace = 0, g_slotFrost = 0, g_slotWeather = 0;
    std::uint8_t g_identityOffset = 0x10, g_worldGroupOffset = 0x38;
    Fields g_fields{};

    // what was sent to which world
    void* g_world = nullptr;
    ULONGLONG g_worldSince = 0;
    ULONGLONG g_nextLook = 0;
    int g_resendStep = 0;
    bool g_touched = false;         // our values are in, the map's own have to go back when it's switched off
    bool g_sentValid = false;
    Values g_sent{};

    // Melt indoors for guns / hands: you under the open sky (looked at 4 times a second)
    bool g_outdoors = true;
    ULONGLONG g_outdoorsAt = 0;

    // the frost states Lootline set (zeroed when it lets go, so the game's own frost starts over), your hits' times,
    // your kills (frozen until they're alive again)
    std::mutex g_mutex;
    std::unordered_set<void*> g_forced;
    std::unordered_map<void*, ULONGLONG> g_hits;
    std::unordered_set<void*> g_frozen;

    constexpr ULONGLONG ICE_HIT_MS = 1600;

    std::int32_t Disp32(const std::uint8_t* at)
    {
        return *reinterpret_cast<const std::int32_t*>(at);
    }

    void Resolve()
    {
        g_resolved = true;
        g_isOutdoors = reinterpret_cast<IsOutdoorsFn>(M::scan("client.dll", Patterns::IsOutdoors));

        if (!g_isOutdoors)
            Unboxer::LogLine("map weather: IsOutdoors not found - Melt indoors can't see roofs (guns / hands stay iced)");

        std::uint8_t* match = M::scan("client.dll", Patterns::MapInfoWeather);

        if (!match)
        {
            Unboxer::LogLine("map weather: MapInfoWeather not found - World -> Frost & wet ground is off");
            return;
        }

        g_manager = reinterpret_cast<void**>(M::GetAbsoluteAddress(match, AT_MANAGER));
        g_worlds = reinterpret_cast<void**>(M::GetAbsoluteAddress(match, AT_WORLDS));
        g_findWorld = reinterpret_cast<FindWorldFn>(M::GetAbsoluteAddress(match, AT_FIND_WORLD));
        g_identityOffset = match[AT_IDENTITY];
        g_worldGroupOffset = match[AT_WORLD_GROUP];
        g_slotRainTrace = Disp32(match + AT_SET_RAIN_TRACE);
        g_slotFrost = Disp32(match + AT_SET_FROST);
        g_slotWeather = Disp32(match + AT_SET_WEATHER);
        g_fields = { Disp32(match + AT_RAIN_TRACE), Disp32(match + AT_FROST), Disp32(match + AT_RAIN), Disp32(match + AT_RIPPLE_STRENGTH),
            Disp32(match + AT_RIPPLE_DIRECTION), Disp32(match + AT_WETNESS), Disp32(match + AT_DRYING) };

        const auto slotFine = [](std::int32_t slot) { return slot >= 0x40 && slot < 0x1000 && slot % 8 == 0; };
        const auto fieldFine = [](int field) { return field > 0x20 && field < 0x4000; };
        const Fields& f = g_fields;

        g_available = g_manager && g_worlds && g_findWorld && slotFine(g_slotRainTrace) && slotFine(g_slotFrost) && slotFine(g_slotWeather) &&
            fieldFine(f.rainTrace) && fieldFine(f.frost) && fieldFine(f.rain) && fieldFine(f.rippleStrength) && fieldFine(f.rippleDirection) &&
            fieldFine(f.wetness) && fieldFine(f.drying);

        char line[256];
        snprintf(line, sizeof(line), "map weather: %s (slots 0x%X 0x%X 0x%X, fields 0x%X 0x%X 0x%X..0x%X)", g_available ? "ok" : "found, but the values look wrong - off",
            g_slotRainTrace, g_slotFrost, g_slotWeather, f.rainTrace, f.frost, f.rain, f.drying);
        Unboxer::LogLine(line);
    }

    // the world an entity lives in, the way CMapInfo looks its own up
    void* WorldOf(std::uint8_t* entity)
    {
        __try
        {
            std::uint8_t* identity = *reinterpret_cast<std::uint8_t**>(entity + g_identityOffset);
            void* worlds = *g_worlds;

            if (!identity || !worlds)
                return nullptr;

            return g_findWorld(worlds, *reinterpret_cast<const int*>(identity + g_worldGroupOffset));
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }

    bool Send(void* world, const Values& v)
    {
        __try
        {
            void* manager = *g_manager;

            if (!manager)
                return false;

            void** vtable = *reinterpret_cast<void***>(manager);
            reinterpret_cast<SetBoolFn>(vtable[g_slotRainTrace / 8])(manager, world, v.rainTrace);
            reinterpret_cast<SetBoolFn>(vtable[g_slotFrost / 8])(manager, world, v.frost);
            reinterpret_cast<SetWeatherFn>(vtable[g_slotWeather / 8])(manager, world, v.rain, v.rippleStrength, v.rippleDirection, v.wetness, v.drying);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // the manager's own answer: is this world frosty now (slot after SetFrost)
    int FrostOn(void* world)
    {
        __try
        {
            void* manager = *g_manager;

            if (!manager)
                return -1;

            using IsFn = bool(__fastcall*)(void* manager, void* world);
            return reinterpret_cast<IsFn>((*reinterpret_cast<void***>(manager))[g_slotFrost / 8 + 1])(manager, world) ? 1 : 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return -1;
        }
    }

    bool ReadOwn(const std::uint8_t* entity, Values& out)
    {
        __try
        {
            const Fields& f = g_fields;
            out.rainTrace = entity[f.rainTrace] != 0;
            out.frost = entity[f.frost] != 0;
            out.rain = *reinterpret_cast<const float*>(entity + f.rain);
            out.rippleStrength = *reinterpret_cast<const float*>(entity + f.rippleStrength);
            out.rippleDirection = *reinterpret_cast<const float*>(entity + f.rippleDirection);
            out.wetness = *reinterpret_cast<const float*>(entity + f.wetness);
            out.drying = *reinterpret_cast<const float*>(entity + f.drying);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            out = {};
            return false;
        }
    }

    // the map's own settings (its info_map_parameters); none: all off
    Values MapOwn(bool* found = nullptr)
    {
        std::vector<EntityScan::Found> list;
        EntityScan::Collect(0, EntityScan::ALL_LAST, [](const char* designer) { return EntityScan::Named(designer, "info_map_parameters"); }, list);

        Values own{};
        if (!list.empty())
            ReadOwn(static_cast<const std::uint8_t*>(list.front().entity), own);

        if (found)
            *found = !list.empty();

        return own;
    }

    // ours where it's switched on, the map's own where not
    Values Wanted(const Values& own)
    {
        const auto& m = Config::menu;
        Values v = own;

        if (m.frostOn)
            v.frost = true;

        if (m.wetOn)
        {
            v.rainTrace = m.wetRoofs;
            v.rain = std::clamp(m.wetRain, 0.0f, 1.0f);
            v.rippleStrength = std::clamp(m.wetRipples, 0.0f, 1.0f);
            v.rippleDirection = std::clamp(m.wetRippleDirection, 0.0f, 360.0f);
            v.wetness = std::clamp(m.wetness, 0.0f, 1.0f);
            v.drying = std::clamp(m.wetDrying, 0.0f, 1.0f);
        }

        return v;
    }

    // an entity only on this PC (the main menu's / previews' characters): its index is 0x4000 or more
    bool ClientSide(void* entity)
    {
        __try
        {
            const std::uint8_t* identity = *reinterpret_cast<std::uint8_t* const*>(static_cast<std::uint8_t*>(entity) + g_identityOffset);
            return identity && (*reinterpret_cast<const std::uint32_t*>(identity + 0x10) & 0x7FFF) >= 0x4000;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // World -> Frost -> who: 0 everyone, 1 enemies, 2 my team, 3 only me
    bool IsWanted(void* entity, C_CSPlayerPawn* local)
    {
        const int who = Config::menu.frostWho;

        if (who <= 0)
            return true;

        if (who >= 3)
            return entity == local;

        if (!local)
            return false;

        const bool sameTeam = static_cast<C_BaseEntity*>(entity)->m_iTeamNum() == local->m_iTeamNum();
        return who == 1 ? !sameTeam : sameTeam;
    }

    bool IsEnemy(void* entity, C_CSPlayerPawn* local)
    {
        return local && entity != local && static_cast<C_BaseEntity*>(entity)->m_iTeamNum() != local->m_iTeamNum();
    }

    bool ReadFrost(void* state, float out[4])
    {
        __try
        {
            std::copy_n(static_cast<const float*>(state), 4, out);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    bool WriteFrost(void* state, const float values[4])
    {
        __try
        {
            std::copy_n(values, 4, static_cast<float*>(state));
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    float Pulse(float amount)
    {
        const float t = static_cast<float>(GetTickCount64() % 600000ull) / 1000.0f;
        return amount * (0.55f + 0.45f * std::sin(t * 2.4f));
    }

    bool LookOutdoors()
    {
        if (!g_isOutdoors)
            return true;

        C_CSPlayerPawn* pawn = I::GetLocalPawn();
        const std::uint32_t originOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BasePlayerPawn->m_vOldOrigin")>();

        if (!pawn || !originOffset)
            return true;

        __try
        {
            const float* origin = reinterpret_cast<const float*>(reinterpret_cast<const std::uint8_t*>(pawn) + originOffset);
            const float from[3] = { origin[0], origin[1], origin[2] + 48.0f };   // the chest, not the floor
            return g_isOutdoors(pawn, from);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return true;
        }
    }
}

bool MapWeather::Available()
{
    if (!g_resolved)
        Resolve();

    return g_available;
}

bool MapWeather::FrostHookInstalled()
{
    return g_frostHook;
}

void MapWeather::SetFrostHookInstalled(bool installed)
{
    g_frostHook = installed;
}

void MapWeather::Tick(bool inGame)
{
    if (!g_resolved)
        Resolve();

    if (!inGame)
    {
        g_world = nullptr;
        g_touched = false;
        g_sentValid = false;
        g_outdoors = true;
        return;
    }

    if (!g_available)
        return;

    const auto& m = Config::menu;
    const bool on = m.frostOn || m.wetOn;

    if (!on && !g_touched)
        return;

    const ULONGLONG now = GetTickCount64();

    if (now < g_nextLook)
        return;

    g_nextLook = now + 200;

    C_CSPlayerPawn* pawn = I::GetLocalPawn();
    void* world = pawn ? WorldOf(reinterpret_cast<std::uint8_t*>(pawn)) : nullptr;

    if (!world)
        return;

    if (world != g_world)
    {
        // a new map: it hands over its own values when its info_map_parameters spawns, so ours go in again a few times
        g_world = world;
        g_worldSince = now;
        g_resendStep = 0;
        g_sentValid = false;

        const std::lock_guard lock(g_mutex);
        g_forced.clear();
        g_hits.clear();
        g_frozen.clear();
    }

    if (!on)
    {
        // switched off: the map's own back
        Send(world, MapOwn());
        g_touched = false;
        g_sentValid = false;
        Unboxer::LogLine("map weather: off - the map's own frost / rain / wetness back");
        return;
    }

    static constexpr ULONGLONG RESEND_AFTER[] = { 1000, 3000, 8000 };
    bool resend = false;

    if (g_resendStep < static_cast<int>(std::size(RESEND_AFTER)) && now - g_worldSince >= RESEND_AFTER[g_resendStep])
    {
        resend = true;
        ++g_resendStep;
    }

    bool mapHasOwn = false;
    const Values wanted = Wanted(MapOwn(&mapHasOwn));

    if ((resend || !g_sentValid || !(wanted == g_sent)) && Send(world, wanted))
    {
        const bool first = !g_sentValid;
        g_sent = wanted;
        g_sentValid = true;
        g_touched = true;

        if (first)
        {
            char line[256];
            snprintf(line, sizeof(line), "map weather: sent - frost %d (the game now says %d), roofs %d, rain %.2f, ripples %.2f / %.0f, wetness %.2f, drying %.2f; the map %s info_map_parameters",
                wanted.frost, FrostOn(world), wanted.rainTrace, wanted.rain, wanted.rippleStrength, wanted.rippleDirection, wanted.wetness, wanted.drying,
                mapHasOwn ? "has its" : "has no");
            Unboxer::LogLine(line);
        }
    }
}

void MapWeather::Restore()
{
    if (!g_available || !g_touched)
        return;

    C_CSPlayerPawn* pawn = I::GetLocalPawn();
    void* world = pawn ? WorldOf(reinterpret_cast<std::uint8_t*>(pawn)) : nullptr;

    if (world && world == g_world)
        Send(world, MapOwn());

    g_touched = false;
    g_sentValid = false;
}

bool MapWeather::FrostBefore(void* state, void* entity)
{
    if (!state || !entity)
        return false;

    const auto& m = Config::menu;
    const bool touch = m.frostOn || (m.wetOn && m.wetPlayers) || m.frostMenuAgent;

    if (!touch)
    {
        const std::lock_guard lock(g_mutex);

        if (!g_forced.empty() && g_forced.erase(state))
        {
            const float none[4]{};
            WriteFrost(state, none);   // let go: the game's own frost starts over from none
        }
    }

    return touch;
}

void MapWeather::FrostAfter(void* state, void* entity, bool touch)
{
    if (!touch)
        return;

    const auto& m = Config::menu;
    float v[4];

    if (!ReadFrost(state, v))
        return;

    const float before[4] = { v[0], v[1], v[2], v[3] };

    if (ClientSide(entity))
    {
        // the main menu's / previews' characters: no world frost there, so it's set outright
        if (m.frostMenuAgent)
        {
            const float amount = m.frostAmount > 0.001f ? m.frostAmount : 1.0f;
            v[0] = v[1] = m.frostPulse ? Pulse(amount) : amount;
        }
        else
        {
            const std::lock_guard lock(g_mutex);

            if (!g_forced.count(state))
                return;

            v[0] = v[1] = v[2] = v[3] = 0.0f;
        }
    }
    else
    {
        C_CSPlayerPawn* local = I::GetLocalPawn();
        const ULONGLONG now = GetTickCount64();
        bool wanted = true;

        if (m.frostOn)
        {
            wanted = IsWanted(entity, local);

            if (!wanted)
            {
                v[0] = v[1] = 0.0f;   // only the picked ones ice over (Enemies: the campers you're looking for)
            }
            else
            {
                // CS2's own (melting indoors, or holding the most it reached), or the fixed amount
                float amount = m.frostAmount > 0.001f ? m.frostAmount : (m.frostMelt ? v[0] : (std::max)(v[0], v[1]));
                const bool enemy = IsEnemy(entity, local);

                if (m.frostHealth && enemy)
                {
                    const int health = static_cast<C_BaseEntity*>(entity)->m_iHealth();
                    if (health > 0 && health < 100)
                        amount = (std::max)(amount, 1.0f - static_cast<float>(health) / 100.0f);
                }

                {
                    const std::lock_guard lock(g_mutex);

                    if (m.frostIceHits)
                        if (const auto hit = g_hits.find(entity); hit != g_hits.end())
                        {
                            const ULONGLONG since = now - hit->second;

                            if (since < ICE_HIT_MS)
                                amount = (std::max)(amount, 1.0f - static_cast<float>(since) / static_cast<float>(ICE_HIT_MS));
                            else
                                g_hits.erase(hit);
                        }

                    if (m.frostKills && g_frozen.count(entity))
                    {
                        if (static_cast<C_BaseEntity*>(entity)->m_iHealth() > 0)
                            g_frozen.erase(entity);   // alive again
                        else
                            amount = 1.0f;
                    }
                }

                if (m.frostPulse)
                    amount = Pulse(amount);

                v[0] = v[1] = std::clamp(amount, 0.0f, 1.0f);
            }
        }

        // wet players: the frost's melt water, held at the wetness
        if (m.wetOn && m.wetPlayers && wanted)
            v[2] = (std::max)(v[2], std::clamp(m.wetness, 0.0f, 1.0f));
    }

    if (v[0] == before[0] && v[1] == before[1] && v[2] == before[2] && v[3] == before[3])
        return;

    if (!WriteFrost(state, v))
        return;

    const std::lock_guard lock(g_mutex);
    g_forced.insert(state);
}

void MapWeather::OnHit(void* pawn)
{
    if (!pawn || !Config::menu.frostOn || !Config::menu.frostIceHits)
        return;

    const std::lock_guard lock(g_mutex);

    if (g_hits.size() < 128)
        g_hits[pawn] = GetTickCount64();
}

void MapWeather::OnKill(void* pawn)
{
    if (!pawn || !Config::menu.frostOn || !Config::menu.frostKills)
        return;

    const std::lock_guard lock(g_mutex);

    if (g_frozen.size() < 128)
        g_frozen.insert(pawn);
}

bool MapWeather::IceShowsNow()
{
    if (!Config::menu.frostMelt)
        return true;

    const ULONGLONG now = GetTickCount64();

    if (now - g_outdoorsAt >= 250)
    {
        g_outdoorsAt = now;
        g_outdoors = LookOutdoors();
    }

    return g_outdoors;
}

bool MapWeather::WeaponIced(std::uint16_t definition, bool isKnife)
{
    const auto& list = Config::menu.frostWeapons;

    if (!definition || list.empty())
        return false;

    const bool picked = std::find(list.begin(), list.end(), static_cast<int>(definition)) != list.end() ||
        (isKnife && std::find(list.begin(), list.end(), FROST_ANY_KNIFE) != list.end());

    return picked && IceShowsNow();
}
