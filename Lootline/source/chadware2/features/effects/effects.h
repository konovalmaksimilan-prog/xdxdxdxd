#pragma once

#include "../../utils/math/vector/vector.h"

// World tab -> Hit & kill: a sound when you hit someone, a sound and an effect when you kill. Only you hear / see them.
// The sounds: Lootline's own (made in memory, its volume), CS2's (its UI sound events, the game's volume), or your
// own hit.wav / kill.wav in %USERPROFILE%\.lootline. The effects: CS2 particle effects at the body (features/world).
namespace Effects
{
    inline constexpr const char* SOUND_NAMES[] = { "Click", "Ding", "Pop", "Bell", "CS2: rare reveal", "CS2: star", "CS2: tick",
        "CS2: gift", "My own .wav" };
    inline constexpr int SOUND_COUNT = static_cast<int>(sizeof(SOUND_NAMES) / sizeof(SOUND_NAMES[0]));

    // effects that stand on their own (CS2's taser / ash body effects need the body's model, its dissolve and ambient
    // sparks are empty now - none of those show from a spot)
    // Game thread (World::FrameTick, a new map): every kill effect loaded, so the first one shows
    void PreloadAll();
    // Windows' audio started and the picked hit / kill sounds made (the first one came late) - on joining and at start-up
    void WarmUpSound();

    inline constexpr const char* EFFECT_NAMES[] = { "Explosion", "Fireworks", "Snow blast", "Molotov", "Bump mine", "Flash",
        "Blood mist", "Balloons", "Feathers", "Coal dust", "Boom", "Lightning strike", "Fire ring", "UFO beam", "Lasers", "Sparks",
        "Confetti", "Bubbles", "Feather burst" };
    inline constexpr int EFFECT_COUNT = static_cast<int>(sizeof(EFFECT_NAMES) / sizeof(EFFECT_NAMES[0]));

    // FireEventClientSide (main thread): you hurt someone / you killed someone (`body`: the body's feet).
    void OnHit(bool headshot);
    void OnKill(const Vector_t& body, bool headshot);

    // The menu's play buttons (any thread): `sound` as a hit (false) or a kill (true) would play it.
    void Preview(int sound, bool kill);
    // The menu's "Test" button: the effect two metres in front of you (in a match).
    void TestEffect(int effect);

    // Render thread, every frame (Menu::render): the kill flash - your screen washed in a colour for a moment when you
    // kill (its edges or all of it) - and a thunder roll that's due. TestKillFlash: the menu's button.
    void DrawOverlay();
    void TestKillFlash();
    // World's Storm: a thunder roll (made here, Lootline's own sound) in `delayMs`.
    void Thunder(int delayMs);
}
