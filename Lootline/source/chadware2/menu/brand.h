#pragma once

#include <cstdint>

#include "../../../external/imgui/imgui.h"

// Lootline's author line, "made by 4EB!K": next to the name at the top of the menu (both styles), in the log and in the
// injector's window. The name isn't one piece of text anywhere: its letters live in several files (ui.cpp, prices.cpp,
// unboxer.cpp) and are put together in brand.cpp. The menu checks that the line is whole and was drawn - every frame,
// from more than one place, each with its own copy of the name's hash. If it isn't, an "unofficial copy" notice with the
// real name shows instead (nothing else changes).
namespace Brand
{
    // the pieces, each in its own file: letter i XOR'd at byte i + 1, how many letters in the low byte
    std::uint64_t PieceUi();        // ui.cpp
    std::uint64_t PiecePrices();    // prices.cpp
    std::uint64_t PieceUnboxer();   // unboxer.cpp

    // FNV-1a of the name
    constexpr std::uint32_t Hash(const char* text)
    {
        std::uint32_t hash = 0x811C9DC5u;
        for (; text && *text; ++text)
            hash = (hash ^ static_cast<std::uint8_t>(*text)) * 0x01000193u;
        return hash;
    }

    const char* Author();      // the pieces put together
    const char* MadeBy();      // "made by " + Author()
    // the pieces are the name, and `expected` (the caller's own copy of its hash) agrees
    bool Intact(std::uint32_t expected);

    // The line from x, its letters standing on `baseline`, in `size` (two tones: "made by" dim, the name in the accent);
    // returns its width. draw = nullptr: measure only. Drawing it tells Check() it's on screen this frame.
    float Draw(ImDrawList* draw, float x, float baseline, float size);

    // End of the menu's frame (menu open): the line was drawn and is whole, else the notice over the menu's top edge.
    void Check(const ImVec2& menuMin, const ImVec2& menuMax, std::uint32_t expected);
    // Every frame, menu open or not: if the name isn't whole, a small "unofficial copy" line at the screen's corner.
    void Watermark(std::uint32_t expected);
}
