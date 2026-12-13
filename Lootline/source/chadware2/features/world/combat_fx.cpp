#include "combat_fx.h"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <random>
#include <vector>

#include "world.h"
#include "../movement/movement.h"
#include "../skinchanger/skin_application.h"
#include "../../menu/menu.h"
#include "../unboxer/unboxer.h"
#include "../../config/config.h"
#include "../../interfaces/interfaces.h"
#include "../../utils/memory/Interface/Interface.h"
#include "../../utils/memory/patternscan/patternscan.h"
#include "../../utils/offsets/offsets.h"
#include "../../utils/schema/schema.h"
#include "../../../patterns.h"
#include "../../../../external/imgui/imgui.h"

#include <cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h>
#include <cs2/entity/C_CSWeaponBase/C_CSWeaponBase.h>

namespace
{
    constexpr float PI = 3.14159265f;

    ULONGLONG Now() { return GetTickCount64(); }

    // ── your eyes / gun (game thread) ──
    bool Eye(Vector_t& eye, float& pitch, float& yaw)
    {
        C_CSPlayerPawn* pawn = I::GetLocalPawn();
        const std::uint32_t originOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BasePlayerPawn->m_vOldOrigin")>();
        const std::uint32_t anglesOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("C_CSPlayerPawn->m_angEyeAngles")>();
        const std::uint32_t flagsOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BaseEntity->m_fFlags")>();

        if (!pawn || !originOffset || !anglesOffset)
            return false;

        const auto* base = reinterpret_cast<const std::uint8_t*>(pawn);
        eye = *reinterpret_cast<const Vector_t*>(base + originOffset);
        const bool ducking = flagsOffset && (*reinterpret_cast<const std::uint32_t*>(base + flagsOffset) & (1u << 1));
        eye.z += ducking ? 46.0f : 64.0f;

        const float* angles = reinterpret_cast<const float*>(base + anglesOffset);
        pitch = angles[0];
        yaw = angles[1];
        return std::isfinite(eye.x) && std::isfinite(pitch) && std::isfinite(yaw);
    }

    bool EyeSafe(Vector_t& eye, float& pitch, float& yaw)
    {
        __try
        {
            return Eye(eye, pitch, yaw);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // ── the gun's muzzle (game thread) ──
    using LookupAttachmentFn = void*(__fastcall*)(void* entity, std::uint8_t* index, const char* name);
    using GetAttachmentFn = void(__fastcall*)(void* entity, std::uint8_t index, float* out);

    struct AttachmentFns
    {
        LookupAttachmentFn lookup = nullptr;
        GetAttachmentFn get = nullptr;
    };

    const AttachmentFns& Attachments()
    {
        static AttachmentFns fns;
        static bool searched = false;

        if (!searched)
        {
            searched = true;

            if (std::uint8_t* site = M::scan("client.dll", Patterns::MuzzleAttachment))
            {
                fns.lookup = reinterpret_cast<LookupAttachmentFn>(M::GetAbsoluteAddress(site, 18));
                fns.get = reinterpret_cast<GetAttachmentFn>(M::GetAbsoluteAddress(site, 38));
            }

            Unboxer::LogLine(fns.lookup && fns.get ? "tracers: the gun's muzzle ok" :
                "tracers: the gun's muzzle NOT found (signature) - tracers start by your eyes");
        }

        return fns;
    }

    // SEH only: the entity's "muzzle_flash" attachment in the world (0 = it has none)
    bool ReadMuzzle(void* entity, Vector_t& out)
    {
        const AttachmentFns& fns = Attachments();

        if (!entity || !fns.lookup || !fns.get)
            return false;

        __try
        {
            std::uint8_t index = 0;
            fns.lookup(entity, &index, "muzzle_flash");

            if (index == 0)
                return false;

            float position[4]{};
            fns.get(entity, index, position);
            out = { position[0], position[1], position[2] };
            return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z) && (out.x != 0.0f || out.y != 0.0f || out.z != 0.0f);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // SEH only: your gun in your hands
    C_BaseEntity* ActiveWeapon(C_CSPlayerPawn* pawn)
    {
        __try
        {
            CCSPlayer_WeaponServices* services = pawn ? pawn->m_pWeaponServices() : nullptr;

            if (!services)
                return nullptr;

            const CBaseHandle handle = services->m_hActiveWeapon();
            return handle.valid() ? I::GameEntity->Instance->Get<C_BaseEntity>(handle.index()) : nullptr;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }

    // the muzzle of the gun you see: the first-person model's (drawn with the viewmodel FOV - DrawOverlay corrects for it),
    // else the gun's own (third person)
    bool CurrentMuzzle(Vector_t& out, bool& firstPerson)
    {
        C_CSPlayerPawn* pawn = I::GetLocalPawn();
        C_BaseEntity* weapon = pawn && I::GameEntity && I::GameEntity->Instance ? ActiveWeapon(pawn) : nullptr;

        if (!weapon)
            return false;

        if (C_BaseEntity* hud = SkinApplication::HudWeaponOf(weapon, pawn); hud && ReadMuzzle(hud, out))
        {
            firstPerson = true;
            return true;
        }

        firstPerson = false;
        return ReadMuzzle(weapon, out);
    }

    bool g_muzzleFirstPerson = false;

    // ── the world camera's matrix (render thread) ──
    const float* g_viewMatrix = nullptr;
    bool g_viewMatrixSearched = false;

    const float* ViewMatrix()
    {
        if (!g_viewMatrixSearched)
        {
            g_viewMatrixSearched = true;

            if (std::uint8_t* site = M::scan("client.dll", Patterns::ViewMatrix))
                g_viewMatrix = reinterpret_cast<const float*>(M::GetAbsoluteAddress(site, 3));
            else if (const std::uintptr_t fresh = Offsets::FreshClient("dwViewMatrix"))
                g_viewMatrix = reinterpret_cast<const float*>(fresh);

            Unboxer::LogLine(g_viewMatrix ? "tracers: view matrix ok" : "tracers: view matrix NOT found - no tracers / damage numbers");
        }

        return g_viewMatrix;
    }

    bool CopyMatrix(const float* from, float to[16])
    {
        __try
        {
            std::memcpy(to, from, sizeof(float) * 16);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    struct Clip
    {
        float x, y, w;
    };

    Clip Project(const float m[16], const Vector_t& p)
    {
        return { m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7],
            m[12] * p.x + m[13] * p.y + m[14] * p.z + m[15] };
    }

    ImVec2 ToScreen(const Clip& c, const ImVec2& display)
    {
        return ImVec2(display.x * 0.5f * (1.0f + c.x / c.w), display.y * 0.5f * (1.0f - c.y / c.w));
    }

    // a segment on screen, cut where it goes behind the camera (false: all of it behind)
    bool Segment(const float m[16], const Vector_t& a, const Vector_t& b, const ImVec2& display, ImVec2& outA, ImVec2& outB)
    {
        constexpr float NEAR_W = 0.1f;
        Clip ca = Project(m, a), cb = Project(m, b);

        if (ca.w < NEAR_W && cb.w < NEAR_W)
            return false;

        if (ca.w < NEAR_W || cb.w < NEAR_W)
        {
            const float t = (NEAR_W - ca.w) / (cb.w - ca.w);
            const Clip cut{ ca.x + (cb.x - ca.x) * t, ca.y + (cb.y - ca.y) * t, NEAR_W };
            (ca.w < NEAR_W ? ca : cb) = cut;
        }

        outA = ToScreen(ca, display);
        outB = ToScreen(cb, display);
        return true;
    }

    // ── what's on screen ──
    struct Tracer
    {
        Vector_t from;           // where it started (the muzzle / your eyes when it was fired)
        Vector_t to;
        ULONGLONG born = 0;
        std::uint32_t rgb = 0;   // 0xRRGGBB
        bool gun = false;        // starts at the gun: drawn from the muzzle where it is now (the barrel on screen)
    };

    // the gun's muzzle (game thread, every frame while tracers start at the gun; read by DrawOverlay under g_mutex)
    Vector_t g_muzzle{};
    bool g_muzzleOk = false;

    struct Number
    {
        Vector_t at;
        int damage = 0;
        bool headshot = false;
        ULONGLONG born = 0;
        float drift = 0.0f;      // a little to the side, so numbers in a row don't sit on each other
        bool screen = false;     // no impact for it: by your crosshair (screen space)
    };

    std::mutex g_mutex;
    std::vector<Tracer> g_tracers;
    std::vector<Number> g_numbers;

    // the last impact of yours (damage numbers go there) and a hit waiting for its impact
    Vector_t g_lastImpact{};
    ULONGLONG g_lastImpactAt = 0;
    int g_pendingDamage = 0;
    bool g_pendingHeadshot = false;
    ULONGLONG g_pendingAt = 0;
    bool g_impactLogged = false;

    std::mt19937 g_random{ std::random_device{}() };

    float Random(float from, float to)
    {
        return std::uniform_real_distribution<float>(from, to)(g_random);
    }

    std::uint32_t HueRgb(float hue)
    {
        const float h = std::fmod(std::fmod(hue, 1.0f) + 1.0f, 1.0f) * 6.0f;
        const float x = 1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f);
        const int sector = static_cast<int>(h);
        const float r = sector == 0 || sector == 5 ? 1.0f : sector == 1 || sector == 4 ? x : 0.0f;
        const float g = sector == 1 || sector == 2 ? 1.0f : sector == 0 || sector == 3 ? x : 0.0f;
        const float b = sector == 3 || sector == 4 ? 1.0f : sector == 2 || sector == 5 ? x : 0.0f;
        const auto byte = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        return (byte(r) << 16) | (byte(g) << 8) | byte(b);
    }

    // g_mutex held
    void AddNumberLocked(const Vector_t& at, int damage, bool headshot, ULONGLONG born, bool screen)
    {
        g_numbers.push_back({ at, damage, headshot, born, Random(-6.0f, 6.0f), screen });

        if (g_numbers.size() > 64)
            g_numbers.erase(g_numbers.begin());
    }

    // g_mutex held: a hit that waited a quarter second for its impact - by your crosshair
    void FlushPendingLocked(ULONGLONG now, bool force)
    {
        if (g_pendingDamage > 0 && (force || now - g_pendingAt >= 250))
        {
            AddNumberLocked({}, g_pendingDamage, g_pendingHeadshot, g_pendingAt, true);
            g_pendingDamage = 0;
        }
    }

    // ── celebrations (game thread) ──
    struct Burst
    {
        ULONGLONG at = 0;
        const char* particle = nullptr;
    };

    std::vector<Burst> g_bursts;

    // ROUND_EFFECT_NAMES' particles (the big photo_ ones; Fireworks: sparks and blasts in turn, Party: everything)
    constexpr const char* ROUND_PARTICLES[] = { "particles/pet_photo/sparks/photo_sparks.vpcf", "particles/pet_photo/explosion/photo_explosion.vpcf",
        "particles/pet_photo/lightning/photo_lightning.vpcf", "particles/pet_photo/fire/photo_fire.vpcf", "particles/pet_photo/ufo/photo_ufo.vpcf",
        "particles/pet_photo/lasers/photo_lasers.vpcf", "particles/pet_photo/sparks/photo_sparks.vpcf",
        "particles/pet_photo/confetti/photo_confetti.vpcf", "particles/pet_photo/bubbles/photo_bubbles.vpcf",
        "particles/pet_photo/feathers/photo_feathers.vpcf", "particles/breakable_fx/balloon_pop.vpcf", nullptr };
    static_assert(std::size(ROUND_PARTICLES) == CombatFx::ROUND_EFFECT_COUNT);

    constexpr int PARTY = CombatFx::ROUND_EFFECT_COUNT - 1;
    std::atomic<int> g_testRound{ -1 };

    void Celebrate(int effect)
    {
        effect = std::clamp(effect, 0, CombatFx::ROUND_EFFECT_COUNT - 1);
        const ULONGLONG now = Now();

        for (int i = 0; i < 9; ++i)
        {
            const char* particle = effect == PARTY ? ROUND_PARTICLES[i % PARTY]
                : effect == 0 ? (i % 2 ? ROUND_PARTICLES[1] : ROUND_PARTICLES[0])
                : ROUND_PARTICLES[effect];
            g_bursts.push_back({ now + static_cast<ULONGLONG>(i) * 280ull + static_cast<ULONGLONG>(Random(0.0f, 120.0f)), particle });
        }
    }

    void RunBursts()
    {
        if (g_bursts.empty())
            return;

        const ULONGLONG now = Now();
        Vector_t eye{};
        float pitch = 0.0f, yaw = 0.0f;
        const bool here = EyeSafe(eye, pitch, yaw);

        for (auto it = g_bursts.begin(); it != g_bursts.end();)
        {
            if (now < it->at)
            {
                ++it;
                continue;
            }

            if (here)
            {
                // around you, mostly in front, above head height
                const float angle = (yaw + Random(-110.0f, 110.0f)) * PI / 180.0f;
                const float distance = Random(140.0f, 380.0f);
                const Vector_t spot{ eye.x + std::cos(angle) * distance, eye.y + std::sin(angle) * distance, eye.z + Random(60.0f, 220.0f) };
                World::SpawnEffect(it->particle, spot);
            }

            it = g_bursts.erase(it);
        }
    }

    // ── ragdolls: CS2's client convars (tier0 VEngineCvar007, the layout from the Nerv convar layer) ──
    //   [icvar + 0x50] = the entries (16 bytes: ConVar*, ..., +0x0A the next index, 0xFFFF ends), ConVar[0] = name,
    //   ConVar[0x58] = the value. Every read is guarded; a value that doesn't look like the convar's is left alone.
    void* g_icvar = nullptr;
    bool g_icvarSearched = false;

    bool Readable(const void* p, std::size_t n)
    {
        return p && !IsBadReadPtr(p, n);
    }

    void* FindConVar(const char* name)
    {
        if (!g_icvar)
            return nullptr;

        const auto base = reinterpret_cast<std::uintptr_t>(g_icvar);

        if (!Readable(reinterpret_cast<void*>(base + 0x50), 8))
            return nullptr;

        const std::uintptr_t entries = *reinterpret_cast<std::uintptr_t*>(base + 0x50);

        if (!entries)
            return nullptr;

        std::uint16_t current = 0;

        for (int guard = 0; guard < 70000 && current != 0xFFFF; ++guard)
        {
            const std::uintptr_t entry = entries + static_cast<std::size_t>(current) * 16;

            if (!Readable(reinterpret_cast<void*>(entry), 16))
                break;

            const std::uintptr_t convar = *reinterpret_cast<std::uintptr_t*>(entry);

            if (convar && Readable(reinterpret_cast<void*>(convar), 0x60))
            {
                const char* convarName = *reinterpret_cast<const char**>(convar);

                if (Readable(convarName, 1) && std::strcmp(convarName, name) == 0)
                    return reinterpret_cast<void*>(convar);
            }

            current = *reinterpret_cast<std::uint16_t*>(entry + 0x0A);
        }

        return nullptr;
    }

    struct RagdollConVar
    {
        const char* name;
        float low, high;          // the range a real value of it is in (else the layout is off: left alone)
        void* convar = nullptr;
        float original = 0.0f;
        bool ok = false;
    };

    RagdollConVar g_ragdollVars[] = {
        { "ragdoll_gravity_scale", -50.0f, 50.0f },
        { "phys_pushscale", 0.0f, 1000.0f },
        { "ragdoll_impact_strength", 0.0f, 100000.0f },
    };

    bool g_ragdollSearched = false;
    bool g_ragdollWritten = false;
    ULONGLONG g_ragdollNextAt = 0;

    float ReadValue(void* convar)
    {
        return Readable(convar, 0x5C) ? *reinterpret_cast<float*>(static_cast<std::uint8_t*>(convar) + 0x58) : NAN;
    }

    void WriteValue(void* convar, float value)
    {
        if (Readable(convar, 0x5C))
            *reinterpret_cast<float*>(static_cast<std::uint8_t*>(convar) + 0x58) = value;
    }

    void FindRagdollVars()
    {
        g_ragdollSearched = true;

        if (!g_icvarSearched)
        {
            g_icvarSearched = true;
            g_icvar = I::Get<void>("tier0.dll", "VEngineCvar0");
        }

        char line[256];
        int length = snprintf(line, sizeof(line), "ragdolls:");

        for (RagdollConVar& var : g_ragdollVars)
        {
            var.convar = FindConVar(var.name);
            const float value = var.convar ? ReadValue(var.convar) : NAN;
            var.ok = var.convar && std::isfinite(value) && value >= var.low && value <= var.high;
            var.original = var.ok ? value : 0.0f;

            if (length > 0 && length < static_cast<int>(sizeof(line)))
                length += snprintf(line + length, sizeof(line) - length, " %s %s", var.name,
                    !var.convar ? "NOT found" : var.ok ? "ok" : "looks wrong (left alone)");
            if (var.ok && length > 0 && length < static_cast<int>(sizeof(line)))
                length += snprintf(line + length, sizeof(line) - length, " (%.2f)", var.original);
        }

        Unboxer::LogLine(line);
    }

    void RestoreRagdolls()
    {
        if (!g_ragdollWritten)
            return;

        for (RagdollConVar& var : g_ragdollVars)
            if (var.ok)
                WriteValue(var.convar, var.original);

        g_ragdollWritten = false;
    }

    void RunRagdolls()
    {
        if (!Config::menu.ragdollOn)
        {
            RestoreRagdolls();
            return;
        }

        const ULONGLONG now = Now();

        if (now < g_ragdollNextAt)
            return;

        g_ragdollNextAt = now + 500;

        if (!g_ragdollSearched)
            FindRagdollVars();

        // gravity x, push x (the convar's own value times this)
        float gravity = 1.0f, push = 1.0f;

        switch (std::clamp(Config::menu.ragdollMode, 0, CombatFx::RAGDOLL_COUNT - 1))
        {
        case 0: gravity = 0.17f; break;                     // the moon
        case 1: gravity = -0.12f; break;                    // they drift up
        case 2: gravity = -2.0f; push = 20.0f; break;      // up and away (the user's tested numbers: push alone did nothing)
        case 3: gravity = 3.0f; break;                      // they drop like stones
        default:
            gravity = std::clamp(Config::menu.ragdollGravity, -2.0f, 5.0f);
            push = std::clamp(Config::menu.ragdollPush, 0.0f, 20.0f);
            break;
        }

        RagdollConVar& gravityVar = g_ragdollVars[0];
        RagdollConVar& pushVar = g_ragdollVars[1];
        RagdollConVar& impactVar = g_ragdollVars[2];

        if (gravityVar.ok)
            WriteValue(gravityVar.convar, gravityVar.original * gravity);
        if (pushVar.ok)
            WriteValue(pushVar.convar, pushVar.original * push);
        if (impactVar.ok)
            WriteValue(impactVar.convar, impactVar.original * push);

        g_ragdollWritten = gravityVar.ok || pushVar.ok || impactVar.ok;
    }

    // ── drawing (render thread) ──
    ImU32 Colour(std::uint32_t rgb, float alpha)
    {
        return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
    }

    std::uint32_t Mix(std::uint32_t a, std::uint32_t b, float t)
    {
        const auto channel = [&](int shift)
        {
            const float x = static_cast<float>((a >> shift) & 0xFF), y = static_cast<float>((b >> shift) & 0xFF);
            return static_cast<std::uint32_t>(std::lround(x + (y - x) * t)) << shift;
        };
        return channel(16) | channel(8) | channel(0);
    }

    // The first-person gun is drawn with its own FOV (viewmodel_fov, 68 by default) - a point of it projected with the world
    // camera lands nearer the middle of the screen than where you see it. Its offset from the middle times this: the world's
    // horizontal spread (from the matrix: 1 / |row 0|) over the gun's (tan(fov / 2) x the screen's aspect x 3 / 4, CS2's
    // 4:3-based FOV). 1 = no correction (third person, a bad matrix).
    float ViewmodelSpread(const float m[16], const ImVec2& display)
    {
        const float row = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        const int width = MenuState::backbufferW.load(std::memory_order_relaxed);
        const int height = MenuState::backbufferH.load(std::memory_order_relaxed);
        const float aspect = width > 0 && height > 0 ? static_cast<float>(width) / static_cast<float>(height) : display.x / std::max(1.0f, display.y);
        const float fov = std::clamp(Movement::ViewmodelFov(), 20.0f, 150.0f);
        const float gun = std::tan(fov * PI / 360.0f) * aspect * 0.75f;

        if (row < 1e-4f || gun < 1e-4f)
            return 1.0f;

        return std::clamp((1.0f / row) / gun, 0.3f, 4.0f);
    }

    // ── the first-person StatTrak counter / name tag glow (SetModuleGlows; g_mutex) ──
    struct ModuleGlow
    {
        Vector_t where{};
        std::uint32_t rgb = 0;   // 0xRRGGBB
    };

    ModuleGlow g_moduleGlows[2];
    int g_moduleGlowCount = 0;

    // A soft halo around each: rings fading outwards, a faint core - the module itself stays readable under it.
    void DrawModuleGlows(ImDrawList* draw, const float m[16], const ImVec2& display, ULONGLONG now, const ModuleGlow* glows, int count)
    {
        const float spread = ViewmodelSpread(m, display);
        const float pulse = 0.85f + 0.15f * std::sin(static_cast<float>(now % 100000) * 0.004f);
        const float size = display.y * 0.022f;

        for (int i = 0; i < count; ++i)
        {
            const Clip c = Project(m, glows[i].where);

            if (c.w <= 0.1f)
                continue;

            const ImVec2 at = ToScreen(Clip{ c.x * spread, c.y * spread, c.w }, display);
            const std::uint32_t rgb = glows[i].rgb;
            const std::uint32_t hot = Mix(rgb, 0xFFFFFF, 0.35f);

            draw->AddCircleFilled(at, size * 2.4f, Colour(rgb, 0.05f * pulse), 40);
            draw->AddCircleFilled(at, size * 1.7f, Colour(rgb, 0.07f * pulse), 36);
            draw->AddCircleFilled(at, size * 1.15f, Colour(rgb, 0.08f * pulse), 32);

            for (int ring = 0; ring < 4; ++ring)
            {
                const float t = static_cast<float>(ring) / 4.0f;
                draw->AddCircle(at, size * (0.9f + t * 1.2f), Colour(ring == 0 ? hot : rgb, (0.32f - t * 0.24f) * pulse), 40, size * (0.5f - t * 0.08f));
            }
        }
    }

    void DrawTracers(ImDrawList* draw, const float m[16], const ImVec2& display, ULONGLONG now, std::vector<Tracer>& tracers, bool muzzleOk,
        const Vector_t& muzzle, bool firstPerson)
    {
        const float life = std::clamp(Config::menu.tracerSeconds, 0.2f, 5.0f) * 1000.0f;
        const float width = std::clamp(Config::menu.tracerWidth, 1.0f, 8.0f);
        const float spread = firstPerson ? ViewmodelSpread(m, display) : 1.0f;

        // the muzzle on screen, now
        bool haveStart = false;
        ImVec2 start;

        if (muzzleOk)
        {
            const Clip c = Project(m, muzzle);

            if (c.w > 0.1f)
            {
                const Clip scaled{ c.x * spread, c.y * spread, c.w };
                start = ToScreen(scaled, display);
                haveStart = true;
            }
        }

        for (const Tracer& t : tracers)
        {
            const float age = static_cast<float>(now - t.born);
            const float alpha = 1.0f - age / life;

            if (alpha <= 0.0f)
                continue;

            ImVec2 a, b;
            const bool follow = t.gun && haveStart;

            if (!Segment(m, follow ? muzzle : t.from, t.to, display, a, b))
                continue;

            if (follow)
                a = start;   // the barrel on screen

            if (Config::menu.tracerGlow)
            {
                draw->AddLine(a, b, Colour(t.rgb, alpha * 0.12f), width * 5.0f);
                draw->AddLine(a, b, Colour(t.rgb, alpha * 0.28f), width * 2.6f);
            }

            draw->AddLine(a, b, Colour(Mix(t.rgb, 0xFFFFFF, 0.45f), alpha), width);

            if (Config::menu.tracerImpacts)
            {
                const float radius = width * 1.6f + 2.0f;

                if (Config::menu.tracerGlow)
                    draw->AddCircleFilled(b, radius * 2.6f, Colour(t.rgb, alpha * 0.18f), 20);

                draw->AddCircleFilled(b, radius, Colour(Mix(t.rgb, 0xFFFFFF, 0.5f), alpha), 16);
            }
        }
    }

    void DrawNumbers(ImDrawList* draw, const float m[16], const ImVec2& display, ULONGLONG now, std::vector<Number>& numbers)
    {
        constexpr float LIFE = 1300.0f;
        ImFont* font = ImGui::GetFont();
        const float size = ImGui::GetFontSize() * 1.35f * std::clamp(Config::menu.damageSize, 0.6f, 2.5f);
        const std::uint32_t colour = static_cast<std::uint32_t>(Config::menu.damageColour);

        for (const Number& n : numbers)
        {
            const float t = static_cast<float>(now - n.born) / LIFE;

            if (t >= 1.0f)
                continue;

            ImVec2 p;

            if (n.screen)
            {
                // by your crosshair, up and to the right, rising over its life
                p = ImVec2(display.x * 0.5f + display.y * 0.045f, display.y * 0.5f - display.y * (0.03f + 0.06f * t));
            }
            else
            {
                // up 40 units over its life, a little to the side
                const Vector_t at{ n.at.x, n.at.y, n.at.z + 8.0f + 40.0f * t };
                const Clip c = Project(m, at);

                if (c.w < 0.1f)
                    continue;

                p = ToScreen(c, display);
            }

            p.x += n.drift * t * 4.0f;

            const bool gold = n.headshot && Config::menu.damageHeadshotGold;
            const float scale = (gold ? 1.3f : 1.0f) * (t < 0.12f ? 0.7f + 2.5f * t : 1.0f);   // a little pop
            const float alpha = t < 0.7f ? 1.0f : 1.0f - (t - 0.7f) / 0.3f;
            const std::uint32_t rgb = gold ? 0xFFC42B : colour;

            char text[16];
            snprintf(text, sizeof(text), "%d", n.damage);
            const float fontSize = size * scale;
            const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
            const ImVec2 pos(p.x - textSize.x * 0.5f, p.y - textSize.y * 0.5f);

            // a dark edge so it reads on anything, then a soft glow and the number
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    if (dx || dy)
                        draw->AddText(font, fontSize, ImVec2(pos.x + dx * 1.5f, pos.y + dy * 1.5f), IM_COL32(0, 0, 0, static_cast<int>(alpha * 160.0f)), text);

            draw->AddText(font, fontSize, pos, Colour(rgb, alpha), text);
        }
    }
}

void CombatFx::OnBulletImpact(const Vector_t& end)
{
    const ULONGLONG now = Now();

    if (!g_impactLogged)
    {
        g_impactLogged = true;
        Unboxer::LogLine("tracers: your first bullet impact event came in");
    }

    // a hit waiting for its impact: the number goes here
    {
        std::lock_guard lock(g_mutex);

        if (g_pendingDamage > 0 && now - g_pendingAt < 250)
        {
            AddNumberLocked(end, g_pendingDamage, g_pendingHeadshot, now, false);
            g_pendingDamage = 0;
        }

        g_lastImpact = end;
        g_lastImpactAt = now;
    }

    if (!Config::menu.tracersOn)
        return;

    Vector_t eye{};
    float pitch = 0.0f, yaw = 0.0f;

    if (!EyeSafe(eye, pitch, yaw))
        return;

    Vector_t from = eye;
    bool gun = false;
    bool firstPerson = false;
    Vector_t muzzle{};

    // from the gun: its muzzle (the game's "muzzle_flash" attachment); without one, a little in front, to the right and
    // down of your eyes
    if (Config::menu.tracerFromGun && CurrentMuzzle(muzzle, firstPerson))
    {
        from = muzzle;
        gun = true;
    }
    else if (Config::menu.tracerFromGun)
    {
        const float p = pitch * PI / 180.0f, y = yaw * PI / 180.0f;
        const Vector_t forward{ std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), -std::sin(p) };
        const Vector_t right{ std::sin(y), -std::cos(y), 0.0f };
        const Vector_t up{ std::sin(p) * std::cos(y), std::sin(p) * std::sin(y), std::cos(p) };
        from.x += forward.x * 18.0f + right.x * 5.0f - up.x * 5.0f;
        from.y += forward.y * 18.0f + right.y * 5.0f - up.y * 5.0f;
        from.z += forward.z * 18.0f + right.z * 5.0f - up.z * 5.0f;
    }

    const std::uint32_t picked = static_cast<std::uint32_t>(Config::menu.tracerColour) & 0xFFFFFF;
    const std::uint32_t rgb = Config::menu.tracerRainbow ? HueRgb(static_cast<float>(now % 6000ull) / 6000.0f) : picked;

    std::lock_guard lock(g_mutex);
    g_tracers.push_back({ from, end, now, rgb, gun });

    if (gun)
    {
        g_muzzle = muzzle;
        g_muzzleOk = true;
        g_muzzleFirstPerson = firstPerson;
    }

    if (g_tracers.size() > 96)
        g_tracers.erase(g_tracers.begin());
}

void CombatFx::OnDamage(int damage, bool headshot)
{
    static bool logged = false;

    if (!logged)
    {
        logged = true;
        char line[96];
        snprintf(line, sizeof(line), "damage numbers: your first hit came in (%d damage%s)", damage, headshot ? ", head" : "");
        Unboxer::LogLine(line);
    }

    if (!Config::menu.damageNumbersOn || damage <= 0)
        return;

    const ULONGLONG now = Now();
    std::lock_guard lock(g_mutex);

    // its bullet's impact came first: there; else the next impact of yours (within a quarter second), else by your
    // crosshair (DrawOverlay)
    if (now - g_lastImpactAt < 250)
    {
        AddNumberLocked(g_lastImpact, damage, headshot, now, false);
        return;
    }

    FlushPendingLocked(now, true);   // one still waiting: shown now
    g_pendingDamage = damage;
    g_pendingHeadshot = headshot;
    g_pendingAt = now;
}

void CombatFx::OnRoundEnd(int winner)
{

    if (winner != 2 && winner != 3)
        return;

    const int team = Config::liveTeam.load(std::memory_order_relaxed) == Config::TEAM_CT ? 3 : 2;

    if (winner == team && Config::menu.celebrateRoundWin)
        Celebrate(Config::menu.celebrateEffect);
    else if (winner != team && Config::menu.celebrateRoundLoss)
        Celebrate(Config::menu.celebrateLoseEffect);
}

void CombatFx::OnMvp()
{
    if (Config::menu.celebrateMvp)
        Celebrate(Config::menu.celebrateEffect);
}

void CombatFx::TestRound(int effect)
{
    g_testRound.store(std::clamp(effect, 0, ROUND_EFFECT_COUNT - 1), std::memory_order_release);
}

void CombatFx::PreloadAll()
{
    for (const char* particle : ROUND_PARTICLES)
        World::Preload(particle);
}

void CombatFx::FrameTick()
{
    if (const int test = g_testRound.exchange(-1, std::memory_order_acq_rel); test >= 0)
        Celebrate(test);

    RunBursts();
    RunRagdolls();

    bool any = false;
    {
        std::lock_guard lock(g_mutex);
        any = std::any_of(g_tracers.begin(), g_tracers.end(), [](const Tracer& t) { return t.gun; });
    }

    if (any && Config::menu.tracersOn && Config::menu.tracerFromGun)
    {
        Vector_t muzzle{};
        bool firstPerson = false;
        const bool ok = CurrentMuzzle(muzzle, firstPerson);
        std::lock_guard lock(g_mutex);
        g_muzzleOk = ok;

        if (ok)
        {
            g_muzzle = muzzle;
            g_muzzleFirstPerson = firstPerson;
        }
    }
}

void CombatFx::DrawOverlay()
{
    if (!I::EngineClient || !I::EngineClient->in_game())
        return;

    const ULONGLONG now = Now();
    std::vector<Tracer> tracers;
    std::vector<Number> numbers;
    bool muzzleOk = false;
    bool firstPerson = false;
    Vector_t muzzle{};
    ModuleGlow glows[2];
    int glowCount = 0;
    {
        std::lock_guard lock(g_mutex);
        muzzleOk = g_muzzleOk;
        muzzle = g_muzzle;
        firstPerson = g_muzzleFirstPerson;
        const float life = std::clamp(Config::menu.tracerSeconds, 0.2f, 5.0f) * 1000.0f;
        std::erase_if(g_tracers, [&](const Tracer& t) { return static_cast<float>(now - t.born) > life; });
        FlushPendingLocked(now, false);
        std::erase_if(g_numbers, [&](const Number& n) { return now - n.born > 1300; });
        glowCount = g_moduleGlowCount;
        std::copy(g_moduleGlows, g_moduleGlows + glowCount, glows);

        if (g_tracers.empty() && g_numbers.empty() && glowCount == 0)
            return;

        tracers = g_tracers;
        numbers = g_numbers;
    }

    const float* source = ViewMatrix();
    float m[16];
    const ImVec2 display = ImGui::GetIO().DisplaySize;

    if (!source || !CopyMatrix(source, m) || display.x < 1.0f || display.y < 1.0f)
        return;

    ImDrawList* draw = ImGui::GetBackgroundDrawList();

    if (glowCount > 0)
        DrawModuleGlows(draw, m, display, now, glows, glowCount);

    if (Config::menu.tracersOn)
        DrawTracers(draw, m, display, now, tracers, muzzleOk, muzzle, firstPerson);

    if (Config::menu.damageNumbersOn)
        DrawNumbers(draw, m, display, now, numbers);
}

void CombatFx::SetModuleGlows(const Vector_t* where, const std::uint32_t* rgb, int count)
{
    std::lock_guard lock(g_mutex);
    g_moduleGlowCount = where && rgb ? std::clamp(count, 0, 2) : 0;

    for (int i = 0; i < g_moduleGlowCount; ++i)
        g_moduleGlows[i] = { where[i], rgb[i] };
}

void CombatFx::Shutdown()
{
    RestoreRagdolls();
    g_bursts.clear();
    std::lock_guard lock(g_mutex);
    g_tracers.clear();
    g_numbers.clear();
    g_moduleGlowCount = 0;
}

bool CombatFx::RagdollsAvailable()
{
    if (!g_ragdollSearched)
        return true;   // not looked yet (the first time it's switched on)

    return std::any_of(std::begin(g_ragdollVars), std::end(g_ragdollVars), [](const RagdollConVar& var) { return var.ok; });
}
