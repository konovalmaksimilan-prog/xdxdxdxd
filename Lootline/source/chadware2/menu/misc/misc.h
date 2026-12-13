#pragma once

// Misc tab: bunnyhop, camera FOV changer, speed meter (features/movement).
void RenderMiscPage();
// Every frame (render thread, menu open or not): Misc -> View's aspect ratio sent to the game when it changed.
void TickViewSettings();
