#pragma once

#include <cstdint>

class C_CSWeaponBase;
class C_EconItemView;

namespace KnifeModelChanger
{
    [[nodiscard]] bool IsKnifeDefinition(std::uint16_t definitionIndex);
    bool Apply(C_CSWeaponBase* weapon, C_EconItemView* item, std::uint16_t targetDefinitionIndex);
    // The knife back to what it was before Apply - its definition, subclass and quality as the game had them (read
    // then, so it works for the default knives too, which Apply doesn't take).
    bool Restore(C_CSWeaponBase* weapon, C_EconItemView* item, std::uint16_t definitionIndex, std::uint32_t subclassId, int quality);
}