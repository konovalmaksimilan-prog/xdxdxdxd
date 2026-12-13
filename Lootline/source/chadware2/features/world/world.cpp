#include "world.h"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

#include "../effects/effects.h"
#include "neon.h"
#include "map_weather.h"
#include "../../utils/entity_scan.h"
#include "combat_fx.h"
#include "../movement/movement.h"
#include "../../utils/offsets/offsets.h"
#include "../skinchanger/skinchanger.h"
#include "../skinchanger/skin_application.h"
#include "../skinchanger/model_check.h"
#include "../skinchanger/item_schema.h"
#include "../../../../external/imgui/imgui.h"
#include "../unboxer/unboxer.h"
#include "../../config/config.h"
#include "../../interfaces/interfaces.h"
#include "../../utils/memory/patternscan/patternscan.h"
#include "../../utils/schema/schema.h"
#include "../../../patterns.h"

#include <cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h>
#include <cs2/entity/C_CSWeaponBase/C_CSWeaponBase.h>
#include <cs2/entity/C_EconEntity/C_EconEntity.h>

namespace
{
    // the UC post's signatures (client.dll)
    using CreateParticleFn = std::int32_t* (__fastcall*)(void* manager, std::int32_t* outIndex, const char* name, std::int32_t attachType,
        void* owner, void* unknown1, void* unknown2, std::int32_t unknown3);
    using SetControlPointFn = bool(__fastcall*)(void* manager, std::int32_t index, std::int32_t point, const Vector_t* position, float blend);
    using DestroyParticleFn = void(__fastcall*)(void* manager, std::int32_t index, bool immediate, bool unknown);

    CreateParticleFn g_create = nullptr;
    SetControlPointFn g_setControlPoint = nullptr;
    DestroyParticleFn g_destroy = nullptr;
    void** g_managerGlobal = nullptr;
    bool g_resolved = false;

    struct WeatherKind
    {
        const char* particle;
        float spacing;     // between the copies' cells (units)
        float height;      // above your feet
        int refreshMs;     // made again this often (an effect that stops by itself); 0 = keeps going
        int maxCount;      // at most this many at once (the heavy ones fewer)
        bool scatter;      // bursts at random spots around you instead of a grid
    };

    // in WEATHER_NAMES' order - effects CS2 still ships (its rain_fx / econ_weather ones are gone, and its drips /
    // ambient sparks are empty shells now)
    constexpr WeatherKind WEATHER[] = {
        { "particles/explosions_fx/explosion_hegrenade_snow_flakes.vpcf", 200.0f, 220.0f, 900, 24, true },
        { "particles/ambient_fx/snow_drift_128.vpcf", 256.0f, 24.0f, 3500, 12, false },
        { nullptr, 0.0f, 0.0f, 0, 0, false },   // Rain: drawn (DrawOverlay)
        { nullptr, 0.0f, 0.0f, 0, 0, false },   // Storm: drawn, with lightning
        { "particles/burning_fx/env_embers_medium.vpcf", 160.0f, 48.0f, 20000, 72, false },
        { "particles/explosions_fx/explosion_c4_ground_residual_ash.vpcf", 220.0f, 160.0f, 20000, 48, false },
        { "particles/ambient_fx/dustmotes_64.vpcf", 96.0f, 48.0f, 20000, 96, false },
        { "particles/environment/ambient_leaves_01.vpcf", 220.0f, 160.0f, 20000, 48, false },
        { "particles/maps/de_overpass/train_paper_debris.vpcf", 260.0f, 80.0f, 20000, 32, false },
        { "particles/maps/gg_vietnam/vietnam_fog_ground.vpcf", 320.0f, 8.0f, 20000, 16, false },        // big smoke sprites: few
        { "particles/maps/de_dust/dust_fog_volume_128_128.vpcf", 260.0f, 40.0f, 20000, 12, false },
    };
    static_assert(std::size(WEATHER) == World::WEATHER_COUNT);

    struct WeatherEffect
    {
        std::int32_t index = -1;
        ULONGLONG bornAt = 0;
        Vector_t offset{};   // scatter: where it is, from the area's middle
    };

    // game thread
    void* g_weatherManager = nullptr;            // the manager the weather was made in (a new map: a new one)
    std::vector<WeatherEffect> g_weather;        // its effects (slot i = copy i of the grid)
    int g_weatherType = -1;
    int g_weatherRadius = -1;
    int g_weatherAmount = -1;
    // particle -> when it's loaded enough to make (precached that long ago); cleared with the map. CS2 loads an effect
    // the map doesn't use in the background: made in the same frame it was precached, it showed nothing (the
    // fireworks, the feathers - the explosion / molotov worked: the map has those already).
    std::unordered_map<std::string, ULONGLONG> g_loadedAt;
    constexpr ULONGLONG LOAD_WAIT_MS = 1500;
    bool g_wasInGame = false;

    struct OneOff
    {
        std::int32_t index = -1;
        ULONGLONG until = 0;
    };
    std::vector<OneOff> g_oneOffs;               // made, released after a few seconds

    // any thread -> FrameTick
    struct Pending
    {
        std::string particle;
        Vector_t position;
        bool inFront = false;   // the position is worked out on the game thread (two metres in front of you)
        ULONGLONG queued = 0;   // when it was asked for (one that never loads is dropped after a while)
    };
    std::mutex g_pendingMutex;
    std::vector<Pending> g_pending;

    std::atomic_bool g_shutdownRequested{ false };   // unload: FrameTick removes everything, then sets done
    std::atomic_bool g_shutdownDone{ false };

    // the global the game loads (mov rcx, [rip+x]) right before most of its own destroy_particle calls
    void** FindManagerGlobal(const std::uint8_t* destroy)
    {
        const auto* base = reinterpret_cast<const std::uint8_t*>(GetModuleHandleA("client.dll"));

        if (!base || !destroy)
            return nullptr;

        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        const std::uint8_t* text = base + nt->OptionalHeader.BaseOfCode;
        const std::size_t size = nt->OptionalHeader.SizeOfCode;
        std::vector<std::pair<const std::uint8_t*, int>> counts;

        for (std::size_t i = 64; i + 5 < size; ++i)
        {
            if (text[i] != 0xE8)
                continue;

            std::int32_t rel = 0;
            std::memcpy(&rel, text + i + 1, sizeof(rel));

            if (text + i + 5 + rel != destroy)
                continue;

            for (std::size_t k = i - 40; k < i; ++k)
            {
                if (text[k] != 0x48 || text[k + 1] != 0x8B || text[k + 2] != 0x0D)
                    continue;

                std::memcpy(&rel, text + k + 3, sizeof(rel));
                const std::uint8_t* global = text + k + 7 + rel;
                auto it = std::find_if(counts.begin(), counts.end(), [&](const auto& c) { return c.first == global; });

                if (it == counts.end())
                    counts.emplace_back(global, 1);
                else
                    ++it->second;
            }
        }

        const auto best = std::max_element(counts.begin(), counts.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        return best != counts.end() && best->second >= 3 ? reinterpret_cast<void**>(const_cast<std::uint8_t*>(best->first)) : nullptr;
    }

    void Resolve()
    {
        if (g_resolved)
            return;

        g_resolved = true;
        g_create = reinterpret_cast<CreateParticleFn>(M::scan("client.dll", Patterns::ParticleCreate));
        g_setControlPoint = reinterpret_cast<SetControlPointFn>(M::scan("client.dll", Patterns::ParticleSetControlPoint));
        g_destroy = reinterpret_cast<DestroyParticleFn>(M::scan("client.dll", Patterns::ParticleDestroy));
        g_managerGlobal = FindManagerGlobal(reinterpret_cast<const std::uint8_t*>(g_destroy));

        char line[160];
        snprintf(line, sizeof(line), "world: particles %s (create %s, move %s, destroy %s, manager %s)",
            g_create && g_setControlPoint && g_destroy && g_managerGlobal ? "ok" : "NOT available",
            g_create ? "ok" : "-", g_setControlPoint ? "ok" : "-", g_destroy ? "ok" : "-", g_managerGlobal ? "ok" : "-");
        Unboxer::LogLine(line);
    }

    void* Manager()
    {
        if (!g_managerGlobal)
            return nullptr;

        __try
        {
            return *g_managerGlobal;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }

    std::int32_t Create(void* manager, const char* particle)
    {
        std::int32_t index = -1;

        __try
        {
            if (!g_create(manager, &index, particle, 8, nullptr, nullptr, nullptr, 0))
                return -1;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return -1;
        }

        return index;
    }

    void Move(void* manager, std::int32_t index, const Vector_t& position)
    {
        __try
        {
            g_setControlPoint(manager, index, 0, &position, 0.0f);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    // immediate: gone now; else it stops making particles and the ones it made finish their life
    void Destroy(void* manager, std::int32_t index, bool immediate = true)
    {
        __try
        {
            g_destroy(manager, index, immediate, false);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    // loaded before the first one is made (the resource system's precache, like the agent models); returns when it's
    // ready to make (game thread)
    ULONGLONG Precache(const std::string& particle)
    {
        const auto it = g_loadedAt.find(particle);

        if (it != g_loadedAt.end())
            return it->second;

        SkinChanger::PrecacheResource(particle);
        const ULONGLONG ready = GetTickCount64() + LOAD_WAIT_MS;
        g_loadedAt.emplace(particle, ready);
        return ready;
    }

    std::unordered_set<std::string> g_spawnLogged;   // one log line per effect: made or not

    void ClearWeather(void* manager)
    {
        if (manager && manager == g_weatherManager)
            for (const WeatherEffect& effect : g_weather)
                if (effect.index >= 0)
                    Destroy(manager, effect.index);

        g_weather.clear();
        g_weatherType = -1;
        g_weatherRadius = -1;
        g_weatherAmount = -1;
        g_weatherManager = nullptr;
    }

    bool Origin(Vector_t& out)
    {
        C_CSPlayerPawn* pawn = I::GetLocalPawn();
        const std::uint32_t offset = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BasePlayerPawn->m_vOldOrigin")>();

        if (!pawn || !offset || pawn->m_iHealth() <= 0)
            return false;

        out = *reinterpret_cast<const Vector_t*>(reinterpret_cast<const std::uint8_t*>(pawn) + offset);
        return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
    }

    float Random01()
    {
        static std::uint32_t state = static_cast<std::uint32_t>(GetTickCount64()) | 1u;
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state & 0xFFFFFF) / static_cast<float>(0x1000000);
    }

    // Copy `slot` of the weather: a grid of (2r+1) x (2r+1) cells around you snapped to the spacing (they stay put while
    // you walk inside a cell, then step a cell along), `amount` copies per cell spread around its middle. Scatter kinds:
    // a random spot in the area, picked each time the copy is made again.
    Vector_t WeatherSpot(const WeatherKind& kind, const WeatherEffect& effect, int slot, int radius, int amount, const Vector_t& origin)
    {
        if (kind.scatter)
            return Vector_t{ origin.x + effect.offset.x, origin.y + effect.offset.y, origin.z + kind.height + effect.offset.z };

        const int side = radius * 2 + 1;
        const int cell = slot / amount;
        const int copy = slot % amount;
        const float cellX = std::floor(origin.x / kind.spacing) * kind.spacing + (cell % side - radius) * kind.spacing;
        const float cellY = std::floor(origin.y / kind.spacing) * kind.spacing + (cell / side - radius) * kind.spacing;

        if (amount == 1)
            return Vector_t{ cellX, cellY, origin.z + kind.height };

        const float angle = 6.2831853f * static_cast<float>(copy) / static_cast<float>(amount);
        const float reach = kind.spacing * 0.32f;
        return Vector_t{ cellX + std::cos(angle) * reach, cellY + std::sin(angle) * reach, origin.z + kind.height + (copy % 3) * 24.0f };
    }

    void RunWeather(void* manager)
    {
        Vector_t origin{};
        const bool on = Config::menu.weatherOn && I::EngineClient && I::EngineClient->in_game() && Origin(origin);

        if (!on || manager != g_weatherManager)
            ClearWeather(manager == g_weatherManager ? manager : nullptr);

        if (!on)
            return;

        const int type = std::clamp(Config::menu.weatherType, 0, World::WEATHER_COUNT - 1);
        const int radius = std::clamp(Config::menu.weatherDensity, 1, 3);
        const int amount = std::clamp(Config::menu.weatherAmount, 1, 6);
        const int side = radius * 2 + 1;
        const ULONGLONG now = GetTickCount64();

        // the kind as Settings -> Advanced tunes it (spacing, height, how often it's made again, the cap)
        WeatherKind kind = WEATHER[type];
        kind.spacing *= std::clamp(Config::menu.weatherSpread, 0.5f, 2.0f);
        kind.height += std::clamp(Config::menu.weatherHeight, -100.0f, 300.0f);
        kind.maxCount = std::min(kind.maxCount, std::clamp(Config::menu.weatherCap, 8, 160));
        if (kind.refreshMs > 0)
            kind.refreshMs = std::max(150, static_cast<int>(kind.refreshMs / std::clamp(Config::menu.weatherBurstRate, 0.25f, 4.0f)));

        const int wanted = std::min(side * side * amount, kind.maxCount);

        if (!kind.particle)
        {
            // Rain / Storm: no particles (DrawOverlay draws them)
            ClearWeather(manager);
            return;
        }

        if (type != g_weatherType || radius != g_weatherRadius || amount != g_weatherAmount || wanted != static_cast<int>(g_weather.size()))
        {
            ClearWeather(manager);
            Precache(kind.particle);
            g_weatherManager = manager;
            g_weatherType = type;
            g_weatherRadius = radius;
            g_weatherAmount = amount;
            g_weather.resize(wanted);
        }

        // made (again) a few a frame: the first ones may wait for the precache, and the ones that stop by themselves
        // are made again with their start times spread out (not all at once)
        int made = 0;

        for (std::size_t slot = 0; slot < g_weather.size() && made < 6; ++slot)
        {
            WeatherEffect& effect = g_weather[slot];
            const bool due = effect.index < 0 || (kind.refreshMs > 0 && now - effect.bornAt >= static_cast<ULONGLONG>(kind.refreshMs));

            if (!due)
                continue;

            if (effect.index >= 0)
                Destroy(manager, effect.index, false);

            if (kind.scatter)
            {
                const float area = (radius + 0.5f) * kind.spacing;
                effect.offset = Vector_t{ (Random01() * 2.0f - 1.0f) * area, (Random01() * 2.0f - 1.0f) * area, Random01() * 80.0f };
            }

            effect.index = Create(manager, kind.particle);
            // the first round: spread over the refresh time so they don't all go again on the same frame
            effect.bornAt = effect.bornAt == 0 && kind.refreshMs > 0 ? now - static_cast<ULONGLONG>(Random01() * kind.refreshMs * 0.8f) : now;
            ++made;

            if (effect.index < 0)
                break;

            Move(manager, effect.index, WeatherSpot(kind, effect, static_cast<int>(slot), radius, amount, origin));
        }

        // the grid follows you (the scattered bursts stay where they were made)
        if (!kind.scatter)
            for (std::size_t slot = 0; slot < g_weather.size(); ++slot)
                if (g_weather[slot].index >= 0)
                    Move(manager, g_weather[slot].index, WeatherSpot(kind, g_weather[slot], static_cast<int>(slot), radius, amount, origin));
    }

    // two metres in front of your eyes (false: not in game / dead)
    bool InFront(Vector_t& out)
    {
        C_CSPlayerPawn* pawn = I::GetLocalPawn();
        const std::uint32_t angles = SchemaFinder::GetCached<hash_32_fnv1a_const("C_CSPlayerPawn->m_angEyeAngles")>();

        if (!pawn || !angles || !Origin(out))
            return false;

        const float* eye = reinterpret_cast<const float*>(reinterpret_cast<const std::uint8_t*>(pawn) + angles);
        const float yaw = eye[1] * 0.0174532925f;

        if (!std::isfinite(yaw))
            return false;

        out.x += std::cos(yaw) * 110.0f;
        out.y += std::sin(yaw) * 110.0f;
        out.z += 40.0f;
        return true;
    }

    void RunOneOffs(void* manager)
    {
        std::vector<Pending> pending;
        {
            std::lock_guard lock(g_pendingMutex);
            pending.swap(g_pending);
        }

        const ULONGLONG now = GetTickCount64();
        std::vector<Pending> later;

        for (Pending& effect : pending)
        {
            // not loaded yet: it waits (the map didn't have it - its first one), a while at most
            if (now < Precache(effect.particle))
            {
                if (!effect.queued)
                    effect.queued = now;
                if (now - effect.queued < 8000)
                    later.push_back(std::move(effect));
                continue;
            }

            Vector_t position = effect.position;

            if (effect.inFront && !InFront(position))
                continue;

            const std::int32_t index = Create(manager, effect.particle.c_str());

            if (g_spawnLogged.insert(effect.particle).second)
            {
                char line[200];
                snprintf(line, sizeof(line), "effects: %s %s", effect.particle.c_str(), index >= 0 ? "made" : "NOT made");
                Unboxer::LogLine(line);
            }

            if (index < 0)
                continue;

            Move(manager, index, position);
            g_oneOffs.push_back({ index, now + static_cast<ULONGLONG>(std::clamp(Config::menu.killEffectSeconds, 1.0f, 12.0f) * 1000.0f) });
        }

        if (!later.empty())
        {
            std::lock_guard lock(g_pendingMutex);
            g_pending.insert(g_pending.begin(), std::make_move_iterator(later.begin()), std::make_move_iterator(later.end()));
        }

        for (auto it = g_oneOffs.begin(); it != g_oneOffs.end();)
        {
            if (now < it->until)
            {
                ++it;
                continue;
            }

            Destroy(manager, it->index);
            it = g_oneOffs.erase(it);
        }
    }
}

// ── what the render thread draws over the game: published here (game thread) ──
namespace
{
    std::atomic_bool g_drawWorld{ false };      // in a match and alive
    std::atomic<float> g_viewYaw{ 0.0f };       // your eyes (the rain moves with them)
    std::atomic<float> g_viewPitch{ 0.0f };

    // the black flashbang: the flash the game was given (its white taken off: m_flFlashMaxAlpha 0), drawn black instead
    std::atomic<ULONGLONG> g_flashStart{ 0 };
    std::atomic<float> g_flashDuration{ 0.0f };
    std::atomic<float> g_flashMax{ 0.0f };      // 0 - 1
    float g_lastFlashDuration = 0.0f;
    float g_lastFlashTime = 0.0f;
    float g_lastFlashMax = 255.0f;
    void* g_flashPawn = nullptr;
    bool g_flashTouched = false;                // we zeroed the game's white: put it back when the option goes off

    struct FlashFields
    {
        std::uint32_t duration = 0, maxAlpha = 0, bangTime = 0;
    };

    FlashFields FlashOffsets()
    {
        FlashFields f;
        f.duration = SchemaFinder::GetCached<hash_32_fnv1a_const("C_CSPlayerPawnBase->m_flFlashDuration")>();
        f.maxAlpha = SchemaFinder::GetCached<hash_32_fnv1a_const("C_CSPlayerPawnBase->m_flFlashMaxAlpha")>();
        f.bangTime = SchemaFinder::GetCached<hash_32_fnv1a_const("C_CSPlayerPawnBase->m_flFlashBangTime")>();
        return f;
    }

    // SEH only: the pawn comes from the game
    bool ReadFlash(void* pawn, const FlashFields& f, float& duration, float& maxAlpha, float& bangTime)
    {
        __try
        {
            const auto* p = static_cast<const std::uint8_t*>(pawn);
            duration = *reinterpret_cast<const float*>(p + f.duration);
            maxAlpha = *reinterpret_cast<const float*>(p + f.maxAlpha);
            bangTime = *reinterpret_cast<const float*>(p + f.bangTime);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    void WriteFlashMax(void* pawn, const FlashFields& f, float maxAlpha)
    {
        __try
        {
            *reinterpret_cast<float*>(static_cast<std::uint8_t*>(pawn) + f.maxAlpha) = maxAlpha;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    // FRAME_RENDER_START: a new flash (its duration / end time changed) is remembered with its strength, and the game's
    // white is taken off before this frame is drawn. Off: the game's own white back.
    void RunBlackFlash(C_CSPlayerPawn* pawn)
    {
        const FlashFields f = FlashOffsets();

        if (!f.duration || !f.maxAlpha || !f.bangTime)
            return;

        if (!Config::menu.blackFlash || !pawn)
        {
            if (g_flashTouched && g_flashPawn && pawn == g_flashPawn)
                WriteFlashMax(pawn, f, g_lastFlashMax);

            g_flashTouched = false;
            g_flashStart.store(0, std::memory_order_relaxed);
            return;
        }

        float duration = 0.0f, maxAlpha = 0.0f, bangTime = 0.0f;
        if (!ReadFlash(pawn, f, duration, maxAlpha, bangTime))
            return;

        if (pawn != g_flashPawn)
        {
            g_flashPawn = pawn;
            g_lastFlashDuration = duration;
            g_lastFlashTime = bangTime;
        }

        if (maxAlpha > 0.0f)
            g_lastFlashMax = maxAlpha;   // what the server sent (it doesn't send it again when it's the same)

        if (duration > 0.0f && (duration != g_lastFlashDuration || bangTime != g_lastFlashTime))
        {
            g_flashStart.store(GetTickCount64(), std::memory_order_relaxed);
            g_flashDuration.store(duration, std::memory_order_relaxed);
            g_flashMax.store(std::clamp(g_lastFlashMax / 255.0f, 0.0f, 1.0f), std::memory_order_relaxed);
        }

        g_lastFlashDuration = duration;
        g_lastFlashTime = bangTime;

        if (maxAlpha != 0.0f)
            WriteFlashMax(pawn, f, 0.0f);

        g_flashTouched = true;
    }

    // ── smoke colour: every smoke grenade still flying gets your colour (the game copies it into the smoke when it pops) ──
    ULONGLONG g_smokeScanAt = 0;

    struct SmokeFields
    {
        std::uint32_t color = 0, spawned = 0;
    };

    void PaintSmoke(void* smoke, const SmokeFields& f, const float rgb[3])
    {
        __try
        {
            auto* s = static_cast<std::uint8_t*>(smoke);
            if (*reinterpret_cast<const bool*>(s + f.spawned))
                return;   // popped already: its colour is in the smoke now

            std::memcpy(s + f.color, rgb, sizeof(float) * 3);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    bool IsSmoke(const void* entity)
    {
        __try
        {
            const auto* identity = *reinterpret_cast<const std::uint8_t* const*>(static_cast<const std::uint8_t*>(entity) + 0x10);
            const char* name = identity ? *reinterpret_cast<const char* const*>(identity + 0x20) : nullptr;
            return name && std::strcmp(name, "smokegrenade_projectile") == 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    void RunSmokeColour(bool inGame)
    {
        if (!Config::menu.smokeColourOn || !inGame || !I::GameEntity || !I::GameEntity->Instance)
            return;

        const ULONGLONG now = GetTickCount64();
        if (now < g_smokeScanAt)
            return;

        g_smokeScanAt = now + 150;   // a smoke flies ~1.5 s before it pops: caught several times

        SmokeFields f;
        f.color = SchemaFinder::GetCached<hash_32_fnv1a_const("C_SmokeGrenadeProjectile->m_vSmokeColor")>();
        f.spawned = SchemaFinder::GetCached<hash_32_fnv1a_const("C_SmokeGrenadeProjectile->m_bSmokeEffectSpawned")>();

        if (!f.color || !f.spawned)
            return;

        static std::vector<EntityScan::Found> smokes;
        EntityScan::Collect(1, EntityScan::NETWORKED_LAST, [](const char* designer) { return EntityScan::Named(designer, "smokegrenade_projectile"); },
            smokes);

        for (const EntityScan::Found& smoke : smokes)
        {
            const int index = smoke.index;
            void* entity = smoke.entity;

            // 0 - 255 (the game's own smoke colour convars are in those numbers)
            int rgb = Config::menu.smokeColour;

            if (Config::menu.smokeRandom)
            {
                // each smoke its own bright colour (from its index: the same smoke keeps it)
                const float hue = std::fmod(static_cast<float>(index) * 0.618034f, 1.0f) * 6.0f;
                const float x = 1.0f - std::fabs(std::fmod(hue, 2.0f) - 1.0f);
                const int sector = static_cast<int>(hue);
                const float r = sector == 0 || sector == 5 ? 1.0f : sector == 1 || sector == 4 ? x : 0.0f;
                const float g = sector == 1 || sector == 2 ? 1.0f : sector == 0 || sector == 3 ? x : 0.0f;
                const float b = sector == 3 || sector == 4 ? 1.0f : sector == 2 || sector == 5 ? x : 0.0f;
                rgb = (static_cast<int>(r * 255.0f) << 16) | (static_cast<int>(g * 255.0f) << 8) | static_cast<int>(b * 255.0f);
            }

            const float color[3] = { static_cast<float>((rgb >> 16) & 0xFF), static_cast<float>((rgb >> 8) & 0xFF), static_cast<float>(rgb & 0xFF) };
            PaintSmoke(entity, f, color);
        }
    }

    // your eyes and whether you're alive in a match, for DrawOverlay
    void PublishView(C_CSPlayerPawn* pawn)
    {
        const std::uint32_t angles = SchemaFinder::GetCached<hash_32_fnv1a_const("C_CSPlayerPawn->m_angEyeAngles")>();
        bool alive = pawn && pawn->m_iHealth() > 0;

        if (alive && angles)
        {
            const float* eye = reinterpret_cast<const float*>(reinterpret_cast<const std::uint8_t*>(pawn) + angles);

            if (std::isfinite(eye[0]) && std::isfinite(eye[1]))
            {
                g_viewPitch.store(eye[0], std::memory_order_relaxed);
                g_viewYaw.store(eye[1], std::memory_order_relaxed);
            }
        }

        g_drawWorld.store(alive, std::memory_order_release);
    }
}

// ── glowing charms: your active gun's charms with CS2's glow outline ──
namespace
{
    // how the charm on the gun in your hands glows: World -> Glowing charms, or the gun's own (Inventory -> Charm glow)
    struct GlowLook
    {
        bool on = false;
        int colour = 0;
        int brightness = 100;
        bool rainbow = false;
        bool pulse = false;
        int look = Unboxer::CHARM_LOOK_NEON;   // the World tab's: neon
    };

    // SEH only: the weapon's item view (its definition)
    std::uint16_t DefinitionOf(C_BaseEntity* weapon)
    {
        __try
        {
            return static_cast<C_EconEntity*>(weapon)->m_AttributeManager()->m_Item()->m_iItemDefinitionIndex();
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
    }

    GlowLook LookFor(C_BaseEntity* weapon)
    {
        // each gun's own (Inventory -> a gun -> Charm); the World tab's switch is gone
        GlowLook look{ false, 0x00E5FF, 100, false, false };

        const std::uint8_t side = Config::liveTeam.load(std::memory_order_relaxed) == Config::TEAM_CT ? Unboxer::EQUIP_CT : Unboxer::EQUIP_T;
        Unboxer::CharmGlow own;

        if (const std::uint16_t definition = DefinitionOf(weapon); definition && Unboxer::EquippedCharmGlow(definition, side, own))
        {
            if (own.mode == Unboxer::CHARM_GLOW_OWN)
                look = { true, own.colour, own.brightness, own.rainbow, own.pulse, std::clamp(own.look, 0, Unboxer::CHARM_LOOK_COUNT - 1) };
            else if (own.mode == Unboxer::CHARM_GLOW_NONE)
                look.on = false;
        }

        return look;
    }

    std::uint32_t CharmGlowColour(const GlowLook& look)
    {
        const float time = static_cast<float>(GetTickCount64() % 600000ull) / 1000.0f;
        float r = static_cast<float>((look.colour >> 16) & 0xFF) / 255.0f;
        float g = static_cast<float>((look.colour >> 8) & 0xFF) / 255.0f;
        float b = static_cast<float>(look.colour & 0xFF) / 255.0f;

        if (look.rainbow)
        {
            // around the colour wheel every 6 s (HSV at full saturation and value)
            const float h = std::fmod(time / 6.0f, 1.0f) * 6.0f;
            const float x = 1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f);
            const int sector = static_cast<int>(h);
            r = sector == 0 || sector == 5 ? 1.0f : sector == 1 || sector == 4 ? x : 0.0f;
            g = sector == 1 || sector == 2 ? 1.0f : sector == 0 || sector == 3 ? x : 0.0f;
            b = sector == 3 || sector == 4 ? 1.0f : sector == 2 || sector == 5 ? x : 0.0f;
        }

        float alpha = static_cast<float>(std::clamp(look.brightness, 10, 100)) / 100.0f;

        if (look.pulse)
            alpha *= 0.35f + 0.65f * (0.5f + 0.5f * std::sin(time * 3.2f));

        const auto byte = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        return byte(r) | (byte(g) << 8) | (byte(b) << 16) | (byte(alpha) << 24);
    }

    void RunCharmGlow(bool inGame)
    {
        C_CSPlayerPawn* pawn = inGame ? I::GetLocalPawn() : nullptr;
        C_BaseEntity* weapon = nullptr;

        if (pawn && pawn->m_iHealth() > 0)
        {
            if (CCSPlayer_WeaponServices* services = pawn->m_pWeaponServices())
            {
                const CBaseHandle handle = services->m_hActiveWeapon();
                weapon = handle.valid() ? I::GameEntity->Instance->Get<C_BaseEntity>(handle.index()) : nullptr;
            }
        }

        // the gun's own setting first (a gun set to its own glow glows even with the World tab's switch off)
        const GlowLook look = weapon ? LookFor(weapon) : GlowLook{};
        if (!look.on)
            weapon = nullptr;

        static bool lit = false;

        if (!weapon && !lit)
            return;

        // neon / tint / colour: the picked colour (the rainbow, the pulse); gold / chrome: white (the material has the colour).
        // Only neon gets CS2's outline - the others are a recolour.
        const bool coloured = look.look == Unboxer::CHARM_LOOK_NEON || look.look == Unboxer::CHARM_LOOK_TINT || look.look == Unboxer::CHARM_LOOK_COLOUR;
        const std::uint32_t colour = coloured ? CharmGlowColour(look) : 0xFFFFFFFFu;
        SkinApplication::GlowCharms(weapon, pawn, weapon != nullptr, colour, look.look == Unboxer::CHARM_LOOK_NEON);
        lit = weapon != nullptr;

        // the whole charm in its material: Neon draws the lit charms (world + first person) with it (tint: none, the
        // charm's own material in the colour)
        static constexpr int STYLES[Unboxer::CHARM_LOOK_COUNT] = { Neon::STYLE_NEON, Neon::STYLE_NONE, Neon::STYLE_SOLID, Neon::STYLE_GOLD,
            Neon::STYLE_CHROME };
        const int style = STYLES[std::clamp(look.look, 0, Unboxer::CHARM_LOOK_COUNT - 1)];
        std::uint32_t handles[8];
        const int count = weapon && style != Neon::STYLE_NONE ? SkinApplication::LitCharmHandles(handles, 8) : 0;
        Neon::SetCharms(handles, count, style);
    }
}

// ── weapon materials (Inventory -> a gun / knife -> Material) ──
namespace
{
    // your last kill (World::OnLocalKill, game thread): the reactive flash
    std::atomic<ULONGLONG> g_killFlashAt{ 0 };
    std::atomic<bool> g_killFlashHead{ false };

    std::uint32_t RainbowRgb(float seconds)
    {
        const float h = std::fmod(seconds / 6.0f, 1.0f) * 6.0f;
        const float x = 1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f);
        const int sector = static_cast<int>(h);
        const float r = sector == 0 || sector == 5 ? 1.0f : sector == 1 || sector == 4 ? x : 0.0f;
        const float g = sector == 1 || sector == 2 ? 1.0f : sector == 0 || sector == 3 ? x : 0.0f;
        const float b = sector == 3 || sector == 4 ? 1.0f : sector == 2 || sector == 5 ? x : 0.0f;
        const auto byte = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        return byte(r) | (byte(g) << 8) | (byte(b) << 16);
    }

    void RunWeaponFinish(bool inGame)
    {
        C_CSPlayerPawn* pawn = inGame ? I::GetLocalPawn() : nullptr;
        C_BaseEntity* weapon = nullptr;

        if (pawn && pawn->m_iHealth() > 0)
        {
            if (CCSPlayer_WeaponServices* services = pawn->m_pWeaponServices())
            {
                const CBaseHandle handle = services->m_hActiveWeapon();
                weapon = handle.valid() ? I::GameEntity->Instance->Get<C_BaseEntity>(handle.index()) : nullptr;
            }
        }

        Unboxer::Finish finish;
        const std::uint8_t side = Config::liveTeam.load(std::memory_order_relaxed) == Config::TEAM_CT ? Unboxer::EQUIP_CT : Unboxer::EQUIP_T;
        const std::uint16_t definition = weapon ? DefinitionOf(weapon) : 0;
        bool found = definition && Unboxer::EquippedFinish(definition, side, finish) && Neon::HookActive();

        // Frost: picked in World -> Frost on guns (any gun, a Lootline item or not), or the item's own Material -> Frost;
        // Melt indoors: not while you're under a roof
        if (definition && Neon::HookActive())
        {
            const ItemDefinitionInfo* weaponInfo = Skins::g_ItemSchema.GetItem(definition);

            if (MapWeather::WeaponIced(definition, weaponInfo && weaponInfo->isKnife))
            {
                finish = Unboxer::Finish{};
                finish.style = Neon::STYLE_FROST;
                found = true;
            }
            else if (found && finish.style == Neon::STYLE_FROST && !MapWeather::IceShowsNow())
            {
                finish.style = Neon::STYLE_NONE;   // melted
            }
        }

        // reactive: your kill with it - neon in the flash colour (gold for a headshot), fading out over FLASH_MS
        constexpr ULONGLONG FLASH_MS = 650;
        const ULONGLONG killAt = g_killFlashAt.load(std::memory_order_acquire);
        const ULONGLONG sinceKill = GetTickCount64() - killAt;
        const bool flashing = found && finish.flash && killAt != 0 && sinceKill < FLASH_MS;

        if (flashing)
        {
            const bool gold = finish.flashGold && g_killFlashHead.load(std::memory_order_relaxed);
            finish.style = Neon::STYLE_NEON;
            finish.colour = gold ? 0xFFC42B : finish.flashColour;
            finish.rainbow = false;
        }

        const bool has = found && finish.style > Neon::STYLE_NONE && finish.style < Neon::STYLE_COUNT;

        static bool lit = false;

        if (!has && !lit)
            return;

        // neon / colour: the picked colour (or the rainbow) on the gun's own render colour; gold / chrome: white (the
        // material has the colour)
        std::uint32_t rgb = 0xFFFFFF;

        if (has && (finish.style == Neon::STYLE_NEON || finish.style == Neon::STYLE_SOLID))
        {
            const std::uint32_t picked = static_cast<std::uint32_t>(finish.colour);
            rgb = finish.rainbow ? RainbowRgb(static_cast<float>(GetTickCount64() % 600000ull) / 1000.0f)
                                 : ((picked >> 16) & 0xFF) | (picked & 0xFF00) | ((picked & 0xFF) << 16);

            if (flashing)   // bright at the kill, a quarter of it at the end
            {
                const float k = 1.0f - 0.75f * static_cast<float>(sinceKill) / static_cast<float>(FLASH_MS);
                const auto channel = [&](int shift) { return static_cast<std::uint32_t>(std::lround(static_cast<float>((rgb >> shift) & 0xFF) * k)) << shift; };
                rgb = channel(0) | channel(8) | channel(16);
            }
        }

        std::uint32_t handles[4];
        const int count = SkinApplication::FinishWeapon(has ? weapon : nullptr, pawn, rgb, handles, 4);

        // a knife's blade only: its own material with the glow on the bright steel (the whole knife if that can't be made)
        const ItemDefinitionInfo* info = has && finish.bladeOnly && finish.style == Neon::STYLE_NEON ? Skins::g_ItemSchema.GetItem(definition) : nullptr;
        const char* knifeModel = info && info->isKnife ? SkinChanger::ModelNameOf(weapon) : nullptr;

        if (!knifeModel || !Neon::SetKnifeBlade(handles, count, knifeModel, rgb))
            Neon::SetWeapon(handles, has ? count : 0, has ? finish.style : Neon::STYLE_NONE);

        lit = has;
    }
}

// ── Inventory -> a gun / knife -> Model: a model of yours on the one in your hands ──
namespace
{
    C_BaseEntity* g_modelWeapon = nullptr;   // the gun that has one of yours (to put its own back)
    std::uint16_t g_modelDefinition = 0;
    std::string g_modelApplied;
    ULONGLONG g_modelAt = 0;                 // the last time it was put on (at most 4 times a second)
    std::string g_modelLogged;

    // its own model back (the item schema's), first and third person
    void PutOwnModelBack(C_CSPlayerPawn* pawn)
    {
        if (g_modelWeapon && !g_modelApplied.empty() && g_modelDefinition)
            if (const ItemDefinitionInfo* info = Skins::g_ItemSchema.GetItem(g_modelDefinition); info && !info->modelName.empty())
            {
                SkinChanger::SetEntityModel(g_modelWeapon, info->modelName.c_str());

                if (C_BaseEntity* hud = pawn ? SkinApplication::HudWeaponOf(g_modelWeapon, pawn) : nullptr)
                    SkinChanger::SetEntityModel(hud, info->modelName.c_str());

                if (pawn)
                    SkinApplication::RebuildHudAnimGraph(g_modelWeapon, pawn);
            }

        g_modelApplied.clear();
    }

    void RunWeaponModel(bool inGame)
    {
        C_CSPlayerPawn* pawn = inGame ? I::GetLocalPawn() : nullptr;
        C_BaseEntity* weapon = nullptr;

        if (pawn && pawn->m_iHealth() > 0 && !SkinChanger::PlayingDemo())
            if (CCSPlayer_WeaponServices* services = pawn->m_pWeaponServices())
            {
                const CBaseHandle handle = services->m_hActiveWeapon();
                weapon = handle.valid() ? I::GameEntity->Instance->Get<C_BaseEntity>(handle.index()) : nullptr;
            }

        const std::uint16_t definition = weapon ? DefinitionOf(weapon) : 0;
        const std::uint8_t side = Config::liveTeam.load(std::memory_order_relaxed) == Config::TEAM_CT ? Unboxer::EQUIP_CT : Unboxer::EQUIP_T;
        std::string wanted;

        // only one that can't crash CS2 (ModelCheck) or that you let through ("Use it anyway")
        if (definition && Unboxer::EquippedWeaponModel(definition, side, wanted) && !ModelCheck::Usable(wanted, ModelCheck::Target::Weapon))
        {
            if (g_modelLogged != wanted)
            {
                g_modelLogged = wanted;
                const ModelCheck::Result check = ModelCheck::Check(wanted, ModelCheck::Target::Weapon);
                char line[400];
                snprintf(line, sizeof(line), "weapon model: %.200s NOT used - %s: %.150s", wanted.c_str(), ModelCheck::Tag(check.verdict), check.detail.c_str());
                Unboxer::LogLine(line);
            }

            wanted.clear();
        }

        // another gun in your hands / none: the old one gets its own back (when it's still that gun)
        if (weapon != g_modelWeapon || definition != g_modelDefinition)
        {
            g_modelApplied.clear();   // a gun put away keeps no state of ours: CS2 gives it its model again when it's drawn
            g_modelWeapon = weapon;
            g_modelDefinition = definition;
        }

        if (!weapon)
            return;

        if (wanted.empty())
        {
            if (!g_modelApplied.empty())
                PutOwnModelBack(pawn);
            return;
        }

        const char* now = SkinChanger::ModelNameOf(weapon);
        C_BaseEntity* hud = SkinApplication::HudWeaponOf(weapon, pawn);
        const char* hudNow = hud ? SkinChanger::ModelNameOf(hud) : nullptr;
        const bool worldOk = now && wanted == now;
        const bool hudOk = !hud || (hudNow && wanted == hudNow);

        if (worldOk && hudOk)
            return;

        const ULONGLONG tick = GetTickCount64();

        if (tick - g_modelAt < 250)
            return;

        g_modelAt = tick;

        if (!worldOk)
            SkinChanger::SetEntityModel(weapon, wanted.c_str());

        if (hud && !hudOk)
            SkinChanger::SetEntityModel(hud, wanted.c_str());

        // the first-person animation graph for the new model (like after a knife change)
        const char* problem = SkinApplication::RebuildHudAnimGraph(weapon, pawn);

        if (g_modelApplied != wanted)
        {
            char line[400];
            snprintf(line, sizeof(line), "weapon model: %.200s on (definition %u)%s%s", wanted.c_str(), static_cast<unsigned>(definition),
                problem && *problem ? " - first-person graph: " : "", problem ? problem : "");
            Unboxer::LogLine(line);
        }

        g_modelApplied = wanted;
    }
}

// ── World -> Hands: your first-person gloves / sleeves in a colour or neon ──
namespace
{
    // where a scene object keeps its owner (neon): found with what's always drawn in first person
    void RunNeonProbe(bool inGame)
    {
        if (Neon::OwnerKnown())
            return;

        C_CSPlayerPawn* pawn = inGame ? I::GetLocalPawn() : nullptr;
        std::uint32_t handles[8]{};
        int count = pawn && pawn->m_iHealth() > 0 ? SkinApplication::HudArmsHandles(pawn, handles, 6) : 0;

        if (pawn && count < 8)
            if (CCSPlayer_WeaponServices* services = pawn->m_pWeaponServices())
            {
                const CBaseHandle handle = services->m_hActiveWeapon();
                C_BaseEntity* weapon = handle.valid() ? I::GameEntity->Instance->Get<C_BaseEntity>(handle.index()) : nullptr;

                if (weapon)
                {
                    handles[count++] = handle.value();

                    if (C_BaseEntity* hud = SkinApplication::HudWeaponOf(weapon, pawn); hud && count < 8)
                        handles[count++] = SkinApplication::HandleOfEntity(hud);
                }
            }

        Neon::SetProbeHandles(handles, count);
    }

    void RunHands(bool inGame)
    {
        static bool lit = false;
        const bool on = Config::menu.gloveLook > 0 || Config::menu.sleeveLook > 0;
        C_CSPlayerPawn* pawn = inGame && on ? I::GetLocalPawn() : nullptr;

        if (!pawn && !lit)
            return;

        std::uint32_t handles[8]{};
        bool gloves[8]{};
        const int count = pawn && pawn->m_iHealth() > 0 ? SkinApplication::HudArmsHandles(pawn, handles, 8, gloves) : 0;
        const float now = static_cast<float>(GetTickCount64() % 600000ull) / 1000.0f;
        const auto colourOf = [now](int picked, bool rainbow)
        {
            const std::uint32_t rgb = static_cast<std::uint32_t>(picked);
            return rainbow ? RainbowRgb(now) : ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16);   // 0xRRGGBB -> bytes R, G, B
        };

        const std::uint32_t gloveRgb = colourOf(Config::menu.gloveColour, Config::menu.gloveRainbow);
        const std::uint32_t sleeveRgb = colourOf(Config::menu.sleeveColour, Config::menu.sleeveRainbow);

        // Frost: Melt indoors takes it off while you're under a roof
        int gloveLook = Config::menu.gloveLook;
        int sleeveLook = Config::menu.sleeveLook;

        if ((gloveLook == Neon::HAND_LOOK_FROST || sleeveLook == Neon::HAND_LOOK_FROST) && count > 0 && !MapWeather::IceShowsNow())
        {
            if (gloveLook == Neon::HAND_LOOK_FROST)
                gloveLook = 0;
            if (sleeveLook == Neon::HAND_LOOK_FROST)
                sleeveLook = 0;
        }

        Neon::SetHands(handles, gloves, count, gloveLook, gloveRgb, sleeveLook, sleeveRgb);

        // Colour: on the parts' render colour (their draws take the tint from it). Neon has its colour in its material:
        // the model stays untinted, so the bare hand in a glove model keeps its own colour.
        SkinApplication::PaintHands(count > 0 ? pawn : nullptr, Config::menu.gloveLook == 1, gloveRgb, Config::menu.sleeveLook == 1, sleeveRgb);
        lit = count > 0;
    }
}

// ── Inventory -> a gun -> StatTrak & name tag ──
namespace
{
    void RunModuleLooks(bool inGame)
    {
        C_CSPlayerPawn* pawn = inGame ? I::GetLocalPawn() : nullptr;
        C_BaseEntity* weapon = nullptr;

        if (pawn && pawn->m_iHealth() > 0)
        {
            if (CCSPlayer_WeaponServices* services = pawn->m_pWeaponServices())
            {
                const CBaseHandle handle = services->m_hActiveWeapon();
                weapon = handle.valid() ? I::GameEntity->Instance->Get<C_BaseEntity>(handle.index()) : nullptr;
            }
        }

        Unboxer::ModuleLook looks[2];
        const std::uint8_t side = Config::liveTeam.load(std::memory_order_relaxed) == Config::TEAM_CT ? Unboxer::EQUIP_CT : Unboxer::EQUIP_T;
        const std::uint16_t definition = weapon ? DefinitionOf(weapon) : 0;
        const bool found = definition && Unboxer::EquippedModuleLooks(definition, side, looks[0], looks[1]);
        static bool lit[2]{};

        // Glow: like the neon charms, world and first person - the StatTrak counter's body in the neon material (its digits
        // stay), the name tag all of it (its letters are printed into its only material: they don't show while it glows).
        // No halo (the user didn't like it): without the neon (no draw hook / material) only CS2's outline, third person.
        static bool neonFailed[2]{};
        Vector_t glowAt[2]{};
        std::uint32_t glowRgb[2]{};
        int glows = 0;
        bool scoped = false;

        if (pawn)
            if (const std::uint32_t offset = SchemaFinder::GetCached<hash_32_fnv1a_const("C_CSPlayerPawn->m_bIsScoped")>())
                scoped = *reinterpret_cast<const bool*>(reinterpret_cast<const std::uint8_t*>(pawn) + offset);

        for (int kind = 0; kind < 2; ++kind)
        {
            const Unboxer::ModuleLook& look = looks[kind];
            const bool on = found && (look.tint || look.glow);

            if (!on && !lit[kind])
                continue;

            // the colour (bytes R, G, B), the outline in it (opaque)
            const std::uint32_t picked = static_cast<std::uint32_t>(look.colour);
            const std::uint32_t rgb = look.rainbow ? RainbowRgb(static_cast<float>(GetTickCount64() % 600000ull) / 1000.0f)
                                                   : ((picked >> 16) & 0xFF) | (picked & 0xFF00) | ((picked & 0xFF) << 16);
            std::uint32_t handles[8]{};
            float hudOrigin[3]{};
            bool hudOk = false;
            const bool neon = on && look.glow && Neon::HookActive() && !neonFailed[kind];
            SkinApplication::LookModules(kind, on ? weapon : nullptr, pawn, on && look.tint, rgb,
                on && look.glow && !neon ? (rgb | 0xFF000000u) : 0, handles, 8, hudOrigin, &hudOk);
            int modules = 0;
            while (modules < 8 && handles[modules])
                ++modules;

            const bool glowOk = kind == 0 ? Neon::SetStatTrakGlow(handles, neon ? modules : 0, rgb) : Neon::SetNameTagGlow(handles, neon ? modules : 0, rgb);

            if (!glowOk && !neonFailed[kind])
            {
                neonFailed[kind] = true;
                Unboxer::LogLine(kind == 0 ? "StatTrak glow: the neon material isn't there - CS2's outline instead" : "name tag glow: the neon material isn't there - CS2's outline instead");
            }

            // every draw of theirs in the colour too (their own colour update misses meshes: the digits, the name)
            Neon::SetTints(kind, handles, on && look.tint ? modules : 0, rgb);
            lit[kind] = on;

            (void)hudOk;
            (void)scoped;
        }

        CombatFx::SetModuleGlows(glowAt, glowRgb, glows);
    }
}

void World::OnLocalKill(bool headshot)
{
    g_killFlashHead.store(headshot, std::memory_order_relaxed);
    g_killFlashAt.store(GetTickCount64(), std::memory_order_release);
}

// ── the world's colours: the map's env_sky (tint, brightness) and its post-processing volumes' exposure ──
namespace
{
    constexpr int MAX_ENTITY_INDEX = 0x7FFE;

    struct SkyState
    {
        int index = 0;
        void* entity = nullptr;
        std::uint32_t tint = 0;            // Color, as the map had it
        std::uint32_t tintLighting = 0;
        float brightness = 1.0f;
        std::uint32_t shownTint = 0;       // what its scene object was last given (UpdateSky)
        float shownBrightness = -1.0f;
        void* material = nullptr;          // m_hSkyMaterial as the map had it (a resource handle)
        void* shownMaterial = nullptr;     // what's in there now
    };

    // A map's fog Sky & fog can change: env_cubemap_fog (its colour comes from the sky; the fog system reads the entity
    // every frame) or env_gradient_fog (a colour of its own).
    struct FogState
    {
        int index = 0;
        void* entity = nullptr;
        bool gradient = false;
        float start = 0.0f;
        float end = 0.0f;
        float opacity = 1.0f;
        bool enabled = false;
        std::uint32_t colour = 0;
        float strength = 1.0f;
    };

    std::vector<FogState> g_fogs;
    std::atomic<int> g_fogCount{ -1 };
    bool g_fogLogged = false;

    // other skies: their handles for this map (FindOrCreateFromResource: +1 each; let go with the map)
    constexpr const char* SKY_PATHS[] = { "materials/skybox/sky_de_dust2.vmat", "materials/skybox/sky_de_mirage.vmat",
        "materials/skybox/sky_de_nuke.vmat", "materials/skybox/sky_de_overpass_01.vmat", "materials/skybox/sky_de_vertigo.vmat",
        "materials/skybox/sky_de_train03.vmat", "materials/skybox/sky_de_annubis.vmat", "materials/skybox/test/s2_de_inferno_sky01.vmat",
        "materials/skybox/sky_hr_aztec_02.vmat", "materials/skybox/sky_hr_aztec_02_v1.vmat", "materials/skybox/cs_italy_s2_skybox_2.vmat",
        "materials/skybox/cs_italy_s2_skybox_2_fog.vmat", "materials/skybox/cs_office_45_0.vmat", "materials/skybox/convoy_sky.vmat",
        "materials/skybox/rush_cloudy_01a.vmat", "materials/skybox/sky_csgo_cloudy01.vmat", "materials/skybox/sky_overcast_01.vmat",
        "materials/skybox/sky_rain_night_01.vmat", "materials/skybox/light_test_sky_sunset_light.vmat",
        "materials/skybox/light_test_sky_default.vmat", "materials/skybox/sky_cs15_daylight01_hdr.vmat", "materials/skybox/sky_black.vmat" };
    static_assert(std::size(SKY_PATHS) == World::SKY_COUNT);

    using FindMaterialFn = void**(__fastcall*)(void* self, void** out, const char* name);
    FindMaterialFn g_findMaterial = nullptr;
    bool g_findMaterialSearched = false;
    void* g_skyHandles[World::SKY_COUNT]{};
    bool g_skyFailed[World::SKY_COUNT]{};   // didn't load on this map: never applied (an error material is a fatal error in CS2)
    int g_skyPicked = -1;                    // the sky picked last (another pick: loaded and checked again)

    using SkyUpdateFn = void(__fastcall*)(void* sky);
    SkyUpdateFn g_skyUpdate = nullptr;
    bool g_skyUpdateSearched = false;

    struct ExposureState
    {
        int index = 0;
        void* entity = nullptr;
        bool control = false;
        float minimum = 1.0f;
        float maximum = 1.0f;
    };

    std::vector<SkyState> g_skies;
    std::vector<ExposureState> g_exposures;
    ULONGLONG g_colourScanAt = 0;
    bool g_coloursWritten = false;

    // entity -> m_pEntity (CEntityIdentity*, +0x10) -> m_designerName (+0x20): the map's class name
    bool Designer(const void* entity, const char* expected)
    {
        __try
        {
            const auto* identity = *reinterpret_cast<const std::uint8_t* const*>(static_cast<const std::uint8_t*>(entity) + 0x10);
            const char* name = identity ? *reinterpret_cast<const char* const*>(identity + 0x20) : nullptr;
            return name && std::strcmp(name, expected) == 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    template <typename T>
    T* Field(void* entity, std::uint32_t offset)
    {
        return offset ? reinterpret_cast<T*>(static_cast<std::uint8_t*>(entity) + offset) : nullptr;
    }

    std::uint32_t SkyTint() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_EnvSky->m_vTintColor")>(); }
    std::uint32_t SkyTintLighting() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_EnvSky->m_vTintColorLightingOnly")>(); }
    std::uint32_t SkyBrightness() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_EnvSky->m_flBrightnessScale")>(); }
    std::uint32_t SkyMaterial() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_EnvSky->m_hSkyMaterial")>(); }
    // env_cubemap_fog / env_gradient_fog
    std::uint32_t CubeFogStart() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_EnvCubemapFog->m_flStartDistance")>(); }
    std::uint32_t CubeFogEnd() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_EnvCubemapFog->m_flEndDistance")>(); }
    std::uint32_t CubeFogOpacity() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_EnvCubemapFog->m_flFogMaxOpacity")>(); }
    std::uint32_t CubeFogActive() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_EnvCubemapFog->m_bActive")>(); }
    std::uint32_t GradFogStart() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_GradientFog->m_flFogStartDistance")>(); }
    std::uint32_t GradFogEnd() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_GradientFog->m_flFogEndDistance")>(); }
    std::uint32_t GradFogOpacity() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_GradientFog->m_flFogMaxOpacity")>(); }
    std::uint32_t GradFogColour() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_GradientFog->m_fogColor")>(); }
    std::uint32_t GradFogStrength() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_GradientFog->m_flFogStrength")>(); }
    std::uint32_t GradFogEnabled() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_GradientFog->m_bIsEnabled")>(); }
    std::uint32_t ExposureControl() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_PostProcessingVolume->m_bExposureControl")>(); }
    std::uint32_t ExposureMin() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_PostProcessingVolume->m_flMinExposure")>(); }
    std::uint32_t ExposureMax() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_PostProcessingVolume->m_flMaxExposure")>(); }

    // the map's own values (false: unreadable)
    bool ReadSky(SkyState& state)
    {
        __try
        {
            if (auto* tint = Field<std::uint32_t>(state.entity, SkyTint())) state.tint = *tint;
            if (auto* tint = Field<std::uint32_t>(state.entity, SkyTintLighting())) state.tintLighting = *tint;
            if (auto* scale = Field<float>(state.entity, SkyBrightness())) state.brightness = *scale;
            if (auto* material = Field<void*>(state.entity, SkyMaterial())) state.material = state.shownMaterial = *material;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    bool ReadExposure(ExposureState& state)
    {
        __try
        {
            if (auto* control = Field<bool>(state.entity, ExposureControl())) state.control = *control;
            if (auto* minimum = Field<float>(state.entity, ExposureMin())) state.minimum = *minimum;
            if (auto* maximum = Field<float>(state.entity, ExposureMax())) state.maximum = *maximum;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    bool ReadFog(FogState& s)
    {
        __try
        {
            if (s.gradient)
            {
                if (auto* p = Field<float>(s.entity, GradFogStart())) s.start = *p;
                if (auto* p = Field<float>(s.entity, GradFogEnd())) s.end = *p;
                if (auto* p = Field<float>(s.entity, GradFogOpacity())) s.opacity = *p;
                if (auto* p = Field<std::uint32_t>(s.entity, GradFogColour())) s.colour = *p;
                if (auto* p = Field<float>(s.entity, GradFogStrength())) s.strength = *p;
                if (auto* p = Field<bool>(s.entity, GradFogEnabled())) s.enabled = *p;
            }
            else
            {
                if (auto* p = Field<float>(s.entity, CubeFogStart())) s.start = *p;
                if (auto* p = Field<float>(s.entity, CubeFogEnd())) s.end = *p;
                if (auto* p = Field<float>(s.entity, CubeFogOpacity())) s.opacity = *p;
                if (auto* p = Field<bool>(s.entity, CubeFogActive())) s.enabled = *p;
            }
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    void WriteFog(const FogState& s, float start, float end, float opacity, bool enabled, std::uint32_t colour, float strength)
    {
        __try
        {
            if (s.gradient)
            {
                if (auto* p = Field<float>(s.entity, GradFogStart())) *p = start;
                if (auto* p = Field<float>(s.entity, GradFogEnd())) *p = end;
                if (auto* p = Field<float>(s.entity, GradFogOpacity())) *p = opacity;
                if (auto* p = Field<std::uint32_t>(s.entity, GradFogColour())) *p = colour;
                if (auto* p = Field<float>(s.entity, GradFogStrength())) *p = strength;
                if (auto* p = Field<bool>(s.entity, GradFogEnabled())) *p = enabled;
            }
            else
            {
                if (auto* p = Field<float>(s.entity, CubeFogStart())) *p = start;
                if (auto* p = Field<float>(s.entity, CubeFogEnd())) *p = end;
                if (auto* p = Field<float>(s.entity, CubeFogOpacity())) *p = opacity;
                if (auto* p = Field<bool>(s.entity, CubeFogActive())) *p = enabled;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    void RestoreFog(const FogState& s)
    {
        WriteFog(s, s.start, s.end, s.opacity, s.enabled, s.colour, s.strength);
    }

    // SEH only: the handle's resource is loaded (its binding's data is there)
    bool HandleReady(void* handle)
    {
        __try
        {
            return handle && *static_cast<void**>(handle) != nullptr;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    void* FindMaterialSafe(const char* name)
    {
        __try
        {
            void* handle = nullptr;
            g_findMaterial(nullptr, &handle, name);
            return handle;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }

    using MaterialNameFn = const char*(__fastcall*)(void* material);

    // SEH only: the handle's material's name (CMaterial2 vtable[0] = GetName: its +0x10, or a default)
    const char* MaterialNameSafe(void* handle)
    {
        __try
        {
            void* material = handle ? *static_cast<void**>(handle) : nullptr;

            if (!material)
                return nullptr;

            const auto getName = reinterpret_cast<MaterialNameFn>((*static_cast<void***>(material))[0]);
            return getName(material);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }

    void PinHandle(void* handle)
    {
        __try
        {
            InterlockedIncrement(reinterpret_cast<volatile LONG*>(static_cast<std::uint8_t*>(handle) + 0x20));
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    // "materials/skybox/sky_de_mirage.vmat" -> "sky_de_mirage" (lowercase)
    std::string SkyStem(const char* path)
    {
        std::string text = path ? path : "";
        const auto slash = text.find_last_of("/\\");
        if (slash != std::string::npos)
            text = text.substr(slash + 1);
        const auto dot = text.find('.');
        if (dot != std::string::npos)
            text = text.substr(0, dot);
        for (char& c : text)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    }

    // Another sky's handle for this map, once it's loaded (null meanwhile / not found)
    void* SkyHandle(int index)
    {
        if (index < 0 || index >= World::SKY_COUNT)
            return nullptr;

        if (!g_findMaterialSearched)
        {
            g_findMaterialSearched = true;
            g_findMaterial = reinterpret_cast<FindMaterialFn>(M::scan("materialsystem2.dll", Patterns::MaterialFind));
            Unboxer::LogLine(g_findMaterial ? "world: other skies ok" : "world: other skies NOT available (signature)");
        }

        if (!g_findMaterial)
            return nullptr;

        if (g_skyFailed[index])
            return nullptr;

        if (!g_skyHandles[index])
        {
            // load it first (CS2's blocking load into the just-in-time manifest - the agent models' precache). Only
            // FindOrCreate made a handle to a material that never loaded: rendered, CS2 stopped with "Attempting to
            // render with error materials" (user, 2026-11-05: Mirage, Rainy night).
            const bool loaded = SkinChanger::PrecacheResource(SKY_PATHS[index]);
            void* handle = loaded ? FindMaterialSafe(SKY_PATHS[index]) : nullptr;
            const char* name = handle ? MaterialNameSafe(handle) : nullptr;
            const std::string got = SkyStem(name), wanted = SkyStem(SKY_PATHS[index]);
            const bool ok = handle && HandleReady(handle) && !got.empty() && got == wanted && got.find("error") == std::string::npos;

            char line[256];
            snprintf(line, sizeof(line), "world: sky \"%s\" %s (load %s, material \"%.80s\")", SKY_PATHS[index], ok ? "loaded" : "NOT used",
                loaded ? "ok" : "not available", name ? name : "-");
            Unboxer::LogLine(line);

            if (!ok)
            {
                g_skyFailed[index] = true;
                return nullptr;
            }

            // one more reference of our own, so CS2 doesn't let it go while it's the sky (a strong handle's count is at
            // the binding's +0x20: materialsystem2 copies one with lock inc [binding + 0x20])
            PinHandle(handle);
            g_skyHandles[index] = handle;
        }

        return HandleReady(g_skyHandles[index]) ? g_skyHandles[index] : nullptr;
    }

    void WriteSkyMaterial(const SkyState& s, void* handle)
    {
        __try
        {
            if (auto* p = Field<void*>(s.entity, SkyMaterial()))
                *p = handle;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    // every couple of seconds: the map's skies / volumes we don't know yet (their own values kept for "off")
    void ScanColourEntities()
    {
        if (!I::GameEntity || !I::GameEntity->Instance)
            return;

        // only the map's skies, fogs and post-processing volumes (a walk over the live entities - EntityScan)
        static std::vector<EntityScan::Found> found;
        EntityScan::Collect(1, EntityScan::ALL_LAST, [](const char* designer)
        {
            return EntityScan::Named(designer, "env_sky") || EntityScan::Named(designer, "env_cubemap_fog") ||
                EntityScan::Named(designer, "env_gradient_fog") || EntityScan::Named(designer, "post_processing_volume");
        }, found);

        for (const EntityScan::Found& item : found)
        {
            const int index = item.index;
            void* entity = item.entity;

            if (EntityScan::Named(item.designer, "env_sky"))
            {
                SkyState state{ index, entity };
                if (std::none_of(g_skies.begin(), g_skies.end(), [&](const SkyState& s) { return s.entity == entity; }) && ReadSky(state))
                    g_skies.push_back(state);
            }
            else if (EntityScan::Named(item.designer, "env_cubemap_fog") || EntityScan::Named(item.designer, "env_gradient_fog"))
            {
                FogState state{ index, entity, EntityScan::Named(item.designer, "env_gradient_fog") };
                if (std::none_of(g_fogs.begin(), g_fogs.end(), [&](const FogState& s) { return s.entity == entity; }) && ReadFog(state))
                    g_fogs.push_back(state);
            }
            else
            {
                ExposureState state{ index, entity };
                if (std::none_of(g_exposures.begin(), g_exposures.end(), [&](const ExposureState& s) { return s.entity == entity; }) &&
                    ReadExposure(state))
                    g_exposures.push_back(state);
            }
        }
    }

    // a remembered entity still being that entity (same index -> same pointer)
    bool Alive(int index, void* entity)
    {
        return I::GameEntity && I::GameEntity->Instance && I::GameEntity->Instance->Get<void>(index) == entity;
    }

    void WriteSky(const SkyState& s, std::uint32_t tint, std::uint32_t tintLighting, float brightness)
    {
        __try
        {
            if (auto* p = Field<std::uint32_t>(s.entity, SkyTint())) *p = tint;
            if (auto* p = Field<std::uint32_t>(s.entity, SkyTintLighting())) *p = tintLighting;
            if (auto* p = Field<float>(s.entity, SkyBrightness())) *p = brightness;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    void CallSkyUpdate(void* sky)
    {
        __try
        {
            g_skyUpdate(sky);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    // the sky's scene object takes the entity's tint / brightness only in its "changed" callback: run it when what
    // we wrote differs from what it shows
    void ShowSky(SkyState& s, std::uint32_t tint, float brightness)
    {
        if (!g_skyUpdateSearched)
        {
            g_skyUpdateSearched = true;
            g_skyUpdate = reinterpret_cast<SkyUpdateFn>(M::scan("client.dll", Patterns::SkyUpdate));
            Unboxer::LogLine(g_skyUpdate ? "world: sky update ok" : "world: sky update NOT found (signature) - the sky colour won't show");
        }

        if (!g_skyUpdate || (s.shownTint == tint && s.shownBrightness == brightness))
            return;

        s.shownTint = tint;
        s.shownBrightness = brightness;
        CallSkyUpdate(s.entity);
    }

    void WriteExposure(const ExposureState& s, bool control, float minimum, float maximum)
    {
        __try
        {
            if (auto* p = Field<bool>(s.entity, ExposureControl())) *p = control;
            if (auto* p = Field<float>(s.entity, ExposureMin())) *p = minimum;
            if (auto* p = Field<float>(s.entity, ExposureMax())) *p = maximum;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    void RunColours(bool inGame)
    {
        const bool sky = Config::menu.skyColourOn;
        const bool light = Config::menu.brightnessOn;

        const bool skyBox = Config::menu.skyBoxOn;
        const bool fog = Config::menu.fogOn;

        if (!inGame)
        {
            g_skies.clear();
            g_exposures.clear();
            g_fogs.clear();
            g_fogCount.store(-1, std::memory_order_relaxed);
            g_fogLogged = false;
            std::fill(std::begin(g_skyHandles), std::end(g_skyHandles), nullptr);   // went with the map
            std::fill(std::begin(g_skyFailed), std::end(g_skyFailed), false);
            g_skyPicked = -1;
            g_coloursWritten = false;
            return;
        }

        if (!sky && !light && !skyBox && !fog && !g_coloursWritten)
            return;

        const ULONGLONG now = GetTickCount64();

        if (now >= g_colourScanAt)
        {
            g_colourScanAt = now + 2000;
            ScanColourEntities();
        }

        // Color is r, g, b, a in memory
        const std::uint32_t rgb = static_cast<std::uint32_t>(Config::menu.skyColour);
        const std::uint32_t color = ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16) | 0xFF000000u;
        const float exposure = std::clamp(Config::menu.brightness, 0.02f, 4.0f);

        std::erase_if(g_skies, [](const SkyState& s) { return !Alive(s.index, s.entity); });
        std::erase_if(g_exposures, [](const ExposureState& s) { return !Alive(s.index, s.entity); });
        std::erase_if(g_fogs, [](const FogState& s) { return !Alive(s.index, s.entity); });
        g_fogCount.store(static_cast<int>(g_fogs.size()), std::memory_order_relaxed);

        // another map's sky (once it's loaded) or the map's own back; a new material needs the sky's update
        // A sky picked (again): loaded and checked again - a handle kept from before can point at a sky CS2 let go of
        // meanwhile (Winter's Office sky: fine the first time, a fatal "error material" after other skies; user 2026-11-05)
        const int picked = skyBox ? std::clamp(Config::menu.skyBox, 0, World::SKY_COUNT - 1) : -1;

        if (picked != g_skyPicked)
        {
            if (picked >= 0)
            {
                g_skyHandles[picked] = nullptr;
                g_skyFailed[picked] = false;
            }

            g_skyPicked = picked;
        }

        void* otherSky = picked >= 0 ? SkyHandle(picked) : nullptr;

        // ... and every frame: the sky that's on is still that loaded sky - if not, the map's own back before it's drawn
        if (otherSky)
        {
            const char* name = MaterialNameSafe(otherSky);
            const std::string got = SkyStem(name);

            if (got.empty() || got != SkyStem(SKY_PATHS[picked]) || got.find("error") != std::string::npos)
            {
                char line[200];
                snprintf(line, sizeof(line), "world: sky \"%s\" isn't loaded any more (material \"%.80s\") - the map's own sky back",
                    SKY_PATHS[picked], name ? name : "-");
                Unboxer::LogLine(line);
                g_skyHandles[picked] = nullptr;
                g_skyFailed[picked] = true;
                otherSky = nullptr;
            }
        }

        for (SkyState& s : g_skies)
        {
            void* wanted = otherSky ? otherSky : s.material;

            if (wanted && wanted != s.shownMaterial)
            {
                WriteSkyMaterial(s, wanted);
                s.shownMaterial = wanted;
                s.shownBrightness = -1.0f;   // ShowSky runs the update
            }

            if (sky)
            {
                const float brightness = std::clamp(Config::menu.skyBrightness, 0.0f, 4.0f);
                WriteSky(s, color, Config::menu.skyLightingToo ? color : s.tintLighting, brightness);
                ShowSky(s, color, brightness);
            }
            else
            {
                WriteSky(s, s.tint, s.tintLighting, s.brightness);
                ShowSky(s, s.tint, s.brightness);
            }
        }

        for (const ExposureState& s : g_exposures)
        {
            if (light)
                WriteExposure(s, true, exposure, exposure);
            else
                WriteExposure(s, s.control, s.minimum, s.maximum);
        }

        // the fog: thicker (its max opacity), closer (where it starts / is full), a gradient fog's colour
        const float thickness = std::clamp(Config::menu.fogThickness, 0, 100) / 100.0f;
        const float closeness = std::clamp(Config::menu.fogDistance, 0, 100) / 100.0f;
        const float fogStart = 1500.0f * (1.0f - closeness);
        const float fogEnd = fogStart + 9000.0f - 8100.0f * closeness;
        const std::uint32_t fogRgb = static_cast<std::uint32_t>(Config::menu.fogColour);
        const std::uint32_t fogColour = ((fogRgb >> 16) & 0xFF) | (fogRgb & 0xFF00) | ((fogRgb & 0xFF) << 16) | 0xFF000000u;

        for (const FogState& s : g_fogs)
        {
            if (fog)
                WriteFog(s, fogStart, fogEnd, thickness, true, Config::menu.fogColourOn ? fogColour : s.colour, s.gradient ? 1.0f : s.strength);
            else
                RestoreFog(s);
        }

        if (fog && !g_fogLogged && now >= g_colourScanAt - 1000)
        {
            g_fogLogged = true;
            const int gradients = static_cast<int>(std::count_if(g_fogs.begin(), g_fogs.end(), [](const FogState& s) { return s.gradient; }));
            char line[128];
            snprintf(line, sizeof(line), "world: fog - the map has %d cubemap fog(s), %d gradient fog(s)", static_cast<int>(g_fogs.size()) - gradients, gradients);
            Unboxer::LogLine(line);
        }

        g_coloursWritten = sky || light || skyBox || fog;
    }
}

int World::FogVolumes()
{
    return g_fogCount.load(std::memory_order_relaxed);
}

void World::FrameTick()
{
    if (g_shutdownRequested.load(std::memory_order_acquire))
    {
        if (!g_shutdownDone.load(std::memory_order_acquire))
        {
            if (void* manager = g_destroy && g_managerGlobal ? Manager() : nullptr)
            {
                ClearWeather(manager);
                for (const OneOff& effect : g_oneOffs)
                    Destroy(manager, effect.index);
            }

            g_oneOffs.clear();

            // the map's own frost / rain / wetness back
            MapWeather::Restore();

            // the map's own sky / exposure / fog back
            for (SkyState& s : g_skies)
            {
                if (Alive(s.index, s.entity))
                {
                    if (s.material && s.shownMaterial != s.material)
                    {
                        WriteSkyMaterial(s, s.material);
                        s.shownMaterial = s.material;
                        s.shownBrightness = -1.0f;
                    }

                    WriteSky(s, s.tint, s.tintLighting, s.brightness);
                    ShowSky(s, s.tint, s.brightness);
                }
            }
            for (const FogState& s : g_fogs)
                if (Alive(s.index, s.entity))
                    RestoreFog(s);
            g_fogs.clear();
            for (const ExposureState& s : g_exposures)
                if (Alive(s.index, s.entity))
                    WriteExposure(s, s.control, s.minimum, s.maximum);

            g_skies.clear();
            g_exposures.clear();
            SkinApplication::GlowCharms(nullptr, nullptr, false, 0);   // the charms dark again
            Neon::SetCharms(nullptr, 0);
            SkinApplication::FinishWeapon(nullptr, nullptr, 0, nullptr, 0);   // the gun's own colour back
            SkinApplication::LookModules(0, nullptr, nullptr, false, 0, 0);   // the StatTrak counter's and name tag's own look back
            SkinApplication::LookModules(1, nullptr, nullptr, false, 0, 0);
            Neon::SetTints(0, nullptr, 0, 0);
            Neon::SetTints(1, nullptr, 0, 0);
            Neon::SetStatTrakGlow(nullptr, 0, 0);
            Neon::SetNameTagGlow(nullptr, 0, 0);
            Neon::SetHands(nullptr, nullptr, 0, 0, 0, 0, 0);
            SkinApplication::PaintHands(nullptr, false, 0, false, 0);   // the hands' own colour back
            Neon::SetWeapon(nullptr, 0, Neon::STYLE_NONE);
            // the gun in your hands in a model of yours: its own back (only if it's still that gun in your hands)
            if (C_CSPlayerPawn* pawn = I::EngineClient && I::EngineClient->in_game() && I::GameEntity && I::GameEntity->Instance ? I::GetLocalPawn() : nullptr)
                if (CCSPlayer_WeaponServices* services = pawn->m_pWeaponServices())
                {
                    const CBaseHandle handle = services->m_hActiveWeapon();
                    if (handle.valid() && I::GameEntity->Instance->Get<C_BaseEntity>(handle.index()) == g_modelWeapon)
                        PutOwnModelBack(pawn);
                }
            g_modelApplied.clear();
            CombatFx::Shutdown();   // the ragdolls' convars back

            // the game's white flashbang back
            if (g_flashTouched && g_flashPawn && I::EngineClient && I::EngineClient->in_game() && I::GetLocalPawn() == g_flashPawn)
                WriteFlashMax(g_flashPawn, FlashOffsets(), g_lastFlashMax);
            g_flashTouched = false;
            g_drawWorld.store(false, std::memory_order_release);
            g_shutdownDone.store(true, std::memory_order_release);
        }

        return;
    }

    const bool inGame = I::EngineClient && I::EngineClient->in_game();

    if (inGame != g_wasInGame)
    {
        g_wasInGame = inGame;
        g_loadedAt.clear();   // the old map's resources went with it

        if (inGame)
        {
            Effects::PreloadAll();
            CombatFx::PreloadAll();
        }
    }

    RunCharmGlow(I::EngineClient && I::EngineClient->in_game() && I::GameEntity && I::GameEntity->Instance);
    RunWeaponFinish(I::EngineClient && I::EngineClient->in_game() && I::GameEntity && I::GameEntity->Instance);
    RunModuleLooks(I::EngineClient && I::EngineClient->in_game() && I::GameEntity && I::GameEntity->Instance);
    RunWeaponModel(I::EngineClient && I::EngineClient->in_game() && I::GameEntity && I::GameEntity->Instance);
    RunHands(I::EngineClient && I::EngineClient->in_game() && I::GameEntity && I::GameEntity->Instance);
    RunNeonProbe(I::EngineClient && I::EngineClient->in_game() && I::GameEntity && I::GameEntity->Instance);
    CombatFx::FrameTick();   // celebrations' fireworks, the ragdolls
    Resolve();

    if (!g_create || !g_setControlPoint || !g_destroy || !g_managerGlobal)
        return;

    void* manager = Manager();

    if (!manager)
    {
        // a map change / the main menu: the old manager's effects went with it
        g_weather.clear();
        g_weatherManager = nullptr;
        g_weatherType = -1;
        g_oneOffs.clear();
        return;
    }

    RunWeather(manager);
    RunOneOffs(manager);
}

void World::ColourTick()
{
    if (g_shutdownRequested.load(std::memory_order_acquire))
        return;   // unloading: FrameTick puts the map's own values back

    const bool inGame = I::EngineClient && I::EngineClient->in_game() && I::GameEntity && I::GameEntity->Instance;
    C_CSPlayerPawn* pawn = inGame ? I::GetLocalPawn() : nullptr;

    RunColours(inGame);
    RunBlackFlash(pawn);
    RunSmokeColour(inGame);
    MapWeather::Tick(inGame);
    PublishView(pawn);
}

void World::Shutdown()
{
    // the game thread (FrameTick) removes them while the hooks still run; a game that doesn't draw (minimized): up to
    // half a second, then they go with the map
    g_shutdownRequested.store(true, std::memory_order_release);

    for (int i = 0; i < 50 && !g_shutdownDone.load(std::memory_order_acquire); ++i)
        Sleep(10);
}

// ── drawn over the game (render thread): the rain, Storm's lightning, the black flashbang ──
namespace
{
    struct Drop
    {
        float x = 0.0f, y = 0.0f;     // 0 - 1 of the screen
        float speed = 1.0f;           // screens a second
        float length = 0.05f;         // of the screen's height
        float alpha = 0.3f;
    };

    std::vector<Drop> g_drops;
    float g_lastYaw = 0.0f, g_lastPitch = 0.0f;
    bool g_haveView = false;
    ULONGLONG g_nextLightning = 0;
    ULONGLONG g_lightningAt = 0;

    float Random(std::uint32_t& state)
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state & 0xFFFFFF) / static_cast<float>(0x1000000);
    }

    void DrawRain(ImDrawList* draw, const ImVec2& display, float dt, bool storm)
    {
        static std::uint32_t seed = 0x9E3779B9u;
        const int wanted = std::clamp(Config::menu.weatherAmount, 1, 6) * (storm ? 140 : 100);

        while (static_cast<int>(g_drops.size()) < wanted)
            g_drops.push_back({ Random(seed), Random(seed), 0.9f + Random(seed) * 0.8f, 0.03f + Random(seed) * 0.05f, 0.12f + Random(seed) * 0.28f });
        if (static_cast<int>(g_drops.size()) > wanted)
            g_drops.resize(wanted);

        // the view turned: the rain slides the other way (about a screen per 90 degrees), so it hangs in the world a bit
        const float yaw = g_viewYaw.load(std::memory_order_relaxed);
        const float pitch = g_viewPitch.load(std::memory_order_relaxed);
        float turnX = 0.0f, turnY = 0.0f;

        if (g_haveView)
        {
            float dyaw = yaw - g_lastYaw;
            dyaw -= 360.0f * std::round(dyaw / 360.0f);
            turnX = std::clamp(dyaw / 90.0f, -0.5f, 0.5f);
            turnY = std::clamp(-(pitch - g_lastPitch) / 70.0f, -0.5f, 0.5f);
        }

        g_lastYaw = yaw;
        g_lastPitch = pitch;
        g_haveView = true;

        // a darker, colder sky
        const float darken = std::clamp(Config::menu.rainDarken, 0.0f, 0.7f) * (storm ? 1.35f : 1.0f);
        draw->AddRectFilled(ImVec2(0.0f, 0.0f), display, IM_COL32(18, 24, 38, static_cast<int>(std::min(0.85f, darken) * 255.0f)));

        const float wind = storm ? 0.22f : 0.08f;   // the streaks' slant (x per y)
        const float thickness = std::max(1.0f, display.y / 900.0f);

        for (Drop& d : g_drops)
        {
            d.y += d.speed * dt * (storm ? 1.35f : 1.0f) + turnY;
            d.x += d.speed * dt * wind * (display.y / display.x) + turnX;

            if (d.y > 1.05f)
            {
                d.y -= 1.1f + Random(seed) * 0.1f;
                d.x = Random(seed);
            }

            d.x -= std::floor(d.x);
            if (d.y < -0.2f)
                d.y += 1.2f;

            const ImVec2 bottom(d.x * display.x, d.y * display.y);
            const ImVec2 top(bottom.x - wind * d.length * display.y, bottom.y - d.length * display.y);
            draw->AddLine(top, bottom, IM_COL32(190, 205, 230, static_cast<int>(d.alpha * 255.0f)), thickness);
        }
    }

    // Storm: now and then the sky lights up white - a double flicker - and the thunder rolls a moment later
    void DrawLightning(ImDrawList* draw, const ImVec2& display)
    {
        static std::uint32_t seed = 0x1234567u;
        const ULONGLONG now = GetTickCount64();

        if (g_nextLightning == 0)
            g_nextLightning = now + 4000;

        if (now >= g_nextLightning)
        {
            g_lightningAt = now;
            g_nextLightning = now + 6000 + static_cast<ULONGLONG>(Random(seed) * 9000.0f);
            Effects::Thunder(600 + static_cast<int>(Random(seed) * 1400.0f));
        }

        const float t = static_cast<float>(now - g_lightningAt) / 1000.0f;
        if (g_lightningAt == 0 || t > 0.6f)
            return;

        // two flashes: 0 - 0.12 s and 0.2 - 0.6 s
        const float a = t < 0.12f ? 0.55f * (1.0f - t / 0.12f) : t < 0.2f ? 0.0f : 0.4f * (1.0f - (t - 0.2f) / 0.4f);
        draw->AddRectFilled(ImVec2(0.0f, 0.0f), display, IM_COL32(225, 232, 255, static_cast<int>(std::max(0.0f, a) * 255.0f)));
    }

    // the black flashbang: like CS's own - full for all but its last 3 s, then fading out over them
    void DrawBlackFlash(ImDrawList* draw, const ImVec2& display)
    {
        const ULONGLONG start = g_flashStart.load(std::memory_order_relaxed);

        if (!Config::menu.blackFlash || start == 0)
            return;

        const float duration = g_flashDuration.load(std::memory_order_relaxed);
        const float elapsed = static_cast<float>(GetTickCount64() - start) / 1000.0f;
        const float left = duration - elapsed;

        if (left <= 0.0f)
            return;

        constexpr float FADE = 3.0f;
        const float strength = duration <= FADE ? left / duration : left >= FADE ? 1.0f : left / FADE;
        const float alpha = std::clamp(strength * g_flashMax.load(std::memory_order_relaxed), 0.0f, 1.0f);
        draw->AddRectFilled(ImVec2(0.0f, 0.0f), display, IM_COL32(0, 0, 0, static_cast<int>(alpha * 255.0f)));
    }
}

void World::DrawOverlay()
{
    if (!g_drawWorld.load(std::memory_order_acquire) || g_shutdownRequested.load(std::memory_order_acquire))
    {
        g_haveView = false;
        return;
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
    const int type = Config::menu.weatherType;

    if (Config::menu.weatherOn && (type == WEATHER_RAIN || type == WEATHER_STORM))
    {
        DrawRain(draw, display, dt, type == WEATHER_STORM);

        if (type == WEATHER_STORM)
            DrawLightning(draw, display);
    }
    else
    {
        g_haveView = false;
    }

    DrawBlackFlash(draw, display);
}

void World::SpawnEffect(const char* particle, const Vector_t& position)
{
    if (!particle || !*particle)
        return;

    std::lock_guard lock(g_pendingMutex);

    if (g_pending.size() < 32)
        g_pending.push_back({ particle, position });
}

void World::Preload(const char* particle)
{
    if (particle && *particle)
        Precache(particle);
}

void World::SpawnInFront(const char* particle)
{
    if (!particle || !*particle)
        return;

    std::lock_guard lock(g_pendingMutex);

    if (g_pending.size() < 32)
        g_pending.push_back({ particle, Vector_t{}, true });
}

bool World::ParticlesAvailable()
{
    return !g_resolved || (g_create && g_setControlPoint && g_destroy && g_managerGlobal);
}
