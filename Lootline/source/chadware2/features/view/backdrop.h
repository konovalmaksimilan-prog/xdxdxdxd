#pragma once

struct IDXGISwapChain;
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ImDrawList;
struct ImVec2;

// The game blurred behind the menu (a theme's "Blur the game behind", Frosted glass's look). Present copies the game's
// frame (before ImGui draws) into a texture and has the GPU make its mip chain; a small mip drawn stretched over the
// window's rectangle - a few times, a little apart - is a soft blur for almost nothing. Render thread only.
namespace Backdrop
{
    // The menu, every frame: blur wanted (the menu is open with a theme that has it on) and how much (1 - 4).
    void SetWanted(bool on, int strength);
    // Present, before ImGui draws: the frame copied and its mips made (only while wanted).
    void Capture(IDXGISwapChain* swapChain, ID3D11Device* device, ID3D11DeviceContext* context);
    // The blurred game behind [min, max] (screen space), with rounded corners. False: no blurred frame (not captured yet,
    // or the screen's format can't make mips).
    bool Draw(ImDrawList* draw, const ImVec2& min, const ImVec2& max, float rounding);
    // A blurred frame is there (Draw will draw).
    [[nodiscard]] bool Ready();
    void Release();
}
