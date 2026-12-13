#pragma once

#include <cstdint>
#include <vector>

class C_CSPlayerPawn;

namespace Config
{
    struct item_skin_t;
}

// Real StatTrak: every kill you get is credited to the gun / knife in your hands. A Lootline item has its own count (two
// "Desert Eagle | Blaze" count apart); a skin that isn't one counts per weapon + skin. Counts live in
// %USERPROFILE%\.standalone_skinchanger\stattrak.json — NOT in the skin configs, so loading a config never rolls your
// counters back.
namespace StatTrakTracker
{
    // Game thread, every frame (alive or dead): watches your match kill count and credits new kills.
    void Poll(C_CSPlayerPawn* localPawn);

    [[nodiscard]] int Get(std::uint16_t definitionIndex, int paintKit);
    void Set(std::uint16_t definitionIndex, int paintKit, int kills);

    // A Lootline item's own count, by its id.
    [[nodiscard]] int GetItem(std::uint64_t itemId);
    void SetItem(std::uint64_t itemId, int kills);

    // The number the game should show for this item: the real count, or the typed one when counting is off.
    [[nodiscard]] int Displayed(std::uint16_t definitionIndex, const Config::item_skin_t& skin);

    // Counts used to be per weapon + skin for Lootline items too, so every copy of a skin showed the same kills. Once,
    // after Lootline's items are loaded: each weapon + skin's old count goes to its oldest copy of these (the lowest id).
    // The number of counts moved.
    struct ItemKey
    {
        std::uint64_t id = 0;
        std::uint16_t definitionIndex = 0;
        int paintKit = 0;
    };
    int AdoptWeaponCounts(const std::vector<ItemKey>& items);

    void Load();          // once, at start (a second call does nothing)
    void SaveIfDirty();   // render thread; cheap when nothing changed
}
