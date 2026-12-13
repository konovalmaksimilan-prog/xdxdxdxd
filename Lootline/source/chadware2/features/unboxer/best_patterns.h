#pragma once

#include <cstdint>

// Add items / Edit this skin -> Best patterns: the patterns (paint seeds) the community prizes for a finish, as buttons.
// Built in (Lootline doesn't go online). Add more rows here - one per seed - e.g. from a list a UC member offered.
namespace BestPatterns
{
    struct Pattern
    {
        std::uint16_t definition;   // the weapon / knife
        int paintKit;               // the finish
        int seed;
        const char* label;          // shown on hover
    };

    inline constexpr int CASE_HARDENED = 44;
    inline constexpr int MARBLE_FADE = 413;

    inline constexpr Pattern LIST[] = {
        // AK-47 | Case Hardened - blue gems
        { 7, CASE_HARDENED, 661, "Blue gem - the famous one" },
        { 7, CASE_HARDENED, 670, "Blue gem" },
        { 7, CASE_HARDENED, 321, "Blue gem" },
        { 7, CASE_HARDENED, 955, "Blue gem" },
        { 7, CASE_HARDENED, 151, "Blue gem" },
        // Five-SeveN | Case Hardened - blue gems
        { 3, CASE_HARDENED, 278, "Blue gem - the famous one" },
        { 3, CASE_HARDENED, 690, "Blue gem" },
        { 3, CASE_HARDENED, 868, "Blue gem" },
        // Karambit | Case Hardened - blue gems
        { 507, CASE_HARDENED, 387, "Blue gem - the famous one" },
        { 507, CASE_HARDENED, 442, "Blue gem" },
        { 507, CASE_HARDENED, 463, "Blue gem" },
        { 507, CASE_HARDENED, 853, "Blue gem" },
        { 507, CASE_HARDENED, 269, "Blue gem" },
        // Karambit | Marble Fade - Fire & Ice (red / blue, no yellow)
        { 507, MARBLE_FADE, 412, "Fire & Ice" },
        { 507, MARBLE_FADE, 16, "Fire & Ice" },
        { 507, MARBLE_FADE, 146, "Fire & Ice" },
        { 507, MARBLE_FADE, 241, "Fire & Ice" },
        { 507, MARBLE_FADE, 359, "Fire & Ice" },
        { 507, MARBLE_FADE, 393, "Fire & Ice" },
        { 507, MARBLE_FADE, 541, "Fire & Ice" },
        { 507, MARBLE_FADE, 602, "Fire & Ice" },
        { 507, MARBLE_FADE, 649, "Fire & Ice" },
        { 507, MARBLE_FADE, 688, "Fire & Ice" },
        { 507, MARBLE_FADE, 701, "Fire & Ice" },
    };
}
