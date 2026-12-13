#pragma once

#include <cstdint>

class C_CSPlayerPawn;

namespace GloveChanger
{
    void Run(C_CSPlayerPawn* localPawn);
    // Another player's gloves (Lootline Online): definition 0 = their side's default gloves. Their account and body
    // groups are left as they are; the game rebuilds the glove model (m_bNeedToReApplyGloves). Game thread.
    bool ApplyTo(C_CSPlayerPawn* pawn, std::uint16_t definition, int paintKit, int seed, float wear);
    void ForceUpdate();
    void Reset();

    // One line in glove_log.txt with the glove item's state (pawn may be null: then just the text).
    void LogEvent(C_CSPlayerPawn* pawn, const char* what);
}