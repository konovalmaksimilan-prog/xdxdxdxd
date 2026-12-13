#pragma once

#include <cstdint>

#include "../../utils/math/vector/vector.h"

// World tab: your own shots and rounds made fancier, only on your screen - nothing here looks at other players:
//  - bullet tracers: a glowing beam from your gun to where each of YOUR bullets hit (bullet_impact of yours);
//  - damage numbers: how much YOUR hit did, floating up from where your bullet landed (never an enemy's position);
//  - celebrations: fireworks / balloons around you when your team wins the round or you're the MVP;
//  - ragdolls: the bodies' physics (CS2's client ragdoll convars: gravity, how hard hits push).
namespace CombatFx
{
    // Game thread (the game event hook): your bullet hit `end`; your hit did `damage`; the round's winner (2 T, 3 CT);
    // you're the round's MVP.
    void OnBulletImpact(const Vector_t& end);
    void OnDamage(int damage, bool headshot);
    void OnRoundEnd(int winner);
    void OnMvp();

    // Game thread, every frame (World::FrameTick): celebrations' fireworks, the ragdoll convars.
    void FrameTick();
    // Render thread (World::DrawOverlay): the tracers and the damage numbers.
    void DrawOverlay();
    // Inventory -> StatTrak & name tag -> Glow: CS2's outline isn't drawn on the first-person gun, so the first-person
    // StatTrak counter / name tag get a soft halo here. Game thread, every frame: where they are (world), each one's colour
    // (bytes R, G, B); count 0 = none (also while scoped: the gun isn't drawn then).
    void SetModuleGlows(const Vector_t* where, const std::uint32_t* rgb, int count);
    // Unload: the ragdoll convars back.
    void Shutdown();

    // World -> Ragdolls: Config::menu.ragdollMode's order
    inline constexpr const char* RAGDOLL_NAMES[] = { "Moon", "Float away", "Launch", "Heavy", "Custom" };
    inline constexpr int RAGDOLL_COUNT = static_cast<int>(sizeof(RAGDOLL_NAMES) / sizeof(RAGDOLL_NAMES[0]));
    // World -> Celebrations: Config::menu.celebrateEffect / celebrateLoseEffect's order (CS2's pet photo effects, Party: all)
    inline constexpr const char* ROUND_EFFECT_NAMES[] = { "Fireworks", "Boom", "Lightning", "Fire", "UFO beam", "Lasers", "Sparks",
        "Confetti", "Bubbles", "Feathers", "Balloons", "Party" };
    inline constexpr int ROUND_EFFECT_COUNT = static_cast<int>(sizeof(ROUND_EFFECT_NAMES) / sizeof(ROUND_EFFECT_NAMES[0]));

    // Any thread: the menu's Test (made around you on the next frame); game thread: every round effect loaded (a new map)
    void TestRound(int effect);
    void PreloadAll();

    // the ragdoll convars were found (the World tab says so when not)
    [[nodiscard]] bool RagdollsAvailable();
}
