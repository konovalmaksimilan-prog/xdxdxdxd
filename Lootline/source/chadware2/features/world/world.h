#pragma once

#include "../../utils/math/vector/vector.h"

// The World tab's game side: CS2's own particle effects - weather around you (snow, embers, ash, dust, leaves, paper:
// copies of the effect that follow you, made again when they stop by themselves) and one-off effects (a kill's). The particle manager's functions are
// the UC ones (create_particle / set_control_point / destroy_particle, all unique on 14195); the manager is the global
// the game loads before its own destroy_particle calls (client+0x222B248 on 14195), found at run time.
namespace World
{
    // FrameStageNotify FRAME_RENDER_END (game thread): the weather made / moved / removed, queued effects spawned and
    // finished ones released.
    void FrameTick();
    // Unload: every particle Lootline made is gone.
    void Shutdown();
    // FrameStageNotify FRAME_RENDER_START (game thread): the map's sky tint / brightness and its exposure (World tab ->
    // Colours) written for this frame; switched off: the map's own values back.
    void ColourTick();

    // Any thread: a one-off effect (a particles/....vpcf) at a spot, made on the next FrameTick. SpawnInFront: two
    // metres in front of you (the menu's "Test" buttons).
    void SpawnEffect(const char* particle, const Vector_t& position);
    void SpawnInFront(const char* particle);
    // Game thread (FrameTick, a new map): load an effect now, so its first one shows (Effects / CombatFx::PreloadAll)
    void Preload(const char* particle);
    // Your kill (hooks' player_death, game thread): Inventory -> Material's "Flash on kills" flashes the gun.
    void OnLocalKill(bool headshot);

    // The functions and the manager were found (the World tab says so when not).
    [[nodiscard]] bool ParticlesAvailable();

    // Render thread, every frame (Menu::render): what World draws over the game - the rain (Rain / Storm: CS2 has no rain
    // particles any more, so it's drawn: streaks that move with your view, a darker sky, Storm's lightning) and the black
    // flashbang (the game's white flash taken off, the same blindness drawn in black).
    void DrawOverlay();

    // The weather kinds, in the menu's order (Config::menu.weatherType). Rain and Storm are drawn (DrawOverlay).
    inline constexpr const char* WEATHER_NAMES[] = { "Snowfall", "Snow drift", "Rain", "Storm", "Embers", "Ash", "Dust", "Leaves", "Paper",
        "Fog", "Dust storm" };
    inline constexpr int WEATHER_RAIN = 2;
    inline constexpr int WEATHER_STORM = 3;
    inline constexpr int WEATHER_COUNT = static_cast<int>(sizeof(WEATHER_NAMES) / sizeof(WEATHER_NAMES[0]));

    // World -> Sky & fog: the skies CS2 ships (pak01's materials/skybox, sky.vfx), Config::menu.skyBox's order
    inline constexpr const char* SKY_NAMES[] = { "Dust II", "Mirage", "Nuke", "Overpass", "Vertigo", "Train", "Anubis", "Inferno", "Aztec",
        "Aztec dusk", "Italy sunset", "Italy fog", "Office snow", "Convoy", "Storm clouds", "Cloudy", "Overcast", "Rainy night", "Sunset",
        "Clear day", "Classic daylight", "Black" };
    inline constexpr int SKY_COUNT = static_cast<int>(sizeof(SKY_NAMES) / sizeof(SKY_NAMES[0]));
    inline constexpr int SKY_RAINY_NIGHT = 17;

    // In a match: how many fogs the map has that Sky & fog can change (-1: not looked yet / not in a match)
    [[nodiscard]] int FogVolumes();
}
