#pragma once

#include <cstdint>

// World -> Frost & wet ground: CS2's own map weather from the Cobblestone update (1.41.9.8).
//
// A map's info_map_parameters (CMapInfo) hands its settings to worldrenderer's CWorldRendererMgr when it spawns: rain
// stopped by roofs, frost on / off (a list of frosty worlds), and rain strength / puddle ripples (strength, direction) /
// wetness / drying (kept per world). Lootline calls the same manager with your values, on any map, only on your PC;
// switched off, the map's own values go back.
//
// Frost: players (and chickens) have a frost state CS2 updates every frame - outdoors it grows, indoors it melts as they
// move (IsOutdoors: a trace up to the sky). Its first 4 floats go to the frost shader: now, peak, melt water, smoothed.
// The FrostUpdateState hook lets Lootline set them per player: a fixed amount, only some players, ice hits, health,
// frozen kills, the main menu's characters, wet players. Guns and hands have no frost state: they get an ice material
// (Neon::STYLE_FROST / HAND_LOOK_FROST).
namespace MapWeather
{
    // Config::menu.frostWeapons: every knife
    inline constexpr int FROST_ANY_KNIFE = 10000;

    // ColourTick (FrameStageNotify FRAME_RENDER_START, game thread): your values sent when they change or the map
    // changes, the map's own back when switched off.
    void Tick(bool inGame);
    // World's unload on the game thread (FrameTick): the map's own values back.
    void Restore();

    // the manager was found (MapInfoWeather) / the frost hook is in (FrostUpdateState) - the menu says so when not
    [[nodiscard]] bool Available();
    [[nodiscard]] bool FrostHookInstalled();
    void SetFrostHookInstalled(bool installed);

    // FrostUpdateState hook (game thread): Before runs before the game's update, After after it (with Before's answer).
    bool FrostBefore(void* state, void* entity);
    void FrostAfter(void* state, void* entity, bool touch);

    // game events (game thread): your hit on / your kill of this pawn - Ice hits / Frozen kills
    void OnHit(void* pawn);
    void OnKill(void* pawn);

    // Game thread: may the ice on guns / hands show now - Melt indoors on: not while you're under a roof
    [[nodiscard]] bool IceShowsNow();
    // Game thread: is the gun with this definition picked in World -> Frost on guns, and may it show now
    [[nodiscard]] bool WeaponIced(std::uint16_t definition, bool isKnife);
}
