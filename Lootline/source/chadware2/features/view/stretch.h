#pragma once

struct IDXGISwapChain;
struct ID3D11Device;
struct ID3D11DeviceContext;

// Misc -> View -> "Stretch the picture": the classic stretched look (4:3 on a 16:9 screen) without changing the
// resolution. The game's finished frame is copied and its middle - the picked aspect ratio's share of it - drawn over
// the whole screen, behind the menu: what a 4:3 resolution stretched by the monitor shows (wider models, the HUD too).
// Changing the engine's aspect ratio only zoomed the picture (CS2 keeps the vertical FOV and the window's shape).
namespace Stretch
{
    // Present (render thread), before ImGui's frame: the frame copied while the stretch is on (the copy is made again
    // when the backbuffer's size / format changes).
    void Capture(IDXGISwapChain* swapChain, ID3D11Device* device, ID3D11DeviceContext* context);
    // Menu::render, first thing: the copy's middle drawn over the screen (ImGui's background draw list).
    void Draw();
    // ResizeBuffers / unload: the copy goes.
    void Release();
}
