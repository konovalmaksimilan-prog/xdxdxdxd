#pragma once

// World tab: weather around you, the world's colours, hit / kill sounds and effects, your player model
// (features/world, features/effects).
void RenderWorldPage();
// Every menu frame: the World tab's 3D preview (Player model -> In your inventory) is closed once the tab isn't shown -
// unless the tab shown now has its own (Add items / Inventory / Cases take it over).
void KeepWorldPreview(bool onScreen, bool otherTabUsesIt);

#include <string>
// "Model is OK": a model of yours marked approved (purple) or not - saved in the settings, ModelCheck told.
void SetModelApproved(const std::string& model, bool approved);
// The purple of "approved" models.
constexpr unsigned int APPROVED_COLOUR = 0xFFFF70B0u;   // IM_COL32(176, 112, 255, 255)
