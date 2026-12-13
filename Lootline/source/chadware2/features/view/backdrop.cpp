#include "backdrop.h"

#include <d3d11.h>
#include <dxgi.h>

#include <algorithm>
#include <cstdint>

#include "../../../../external/imgui/imgui.h"

namespace
{
    // render thread only (Present and Menu::render run there)
    ID3D11Texture2D* g_texture = nullptr;        // the frame, with its mip chain
    ID3D11ShaderResourceView* g_all = nullptr;   // all of it (GenerateMips)
    ID3D11ShaderResourceView* g_blur = nullptr;  // one small mip: the blur
    D3D11_TEXTURE2D_DESC g_desc{};
    UINT g_levels = 0;
    int g_blurLevel = -1;
    bool g_wanted = false;
    int g_strength = 2;
    bool g_haveFrame = false;
    bool g_unsupported = false;                  // this screen's format can't make mips (then no blur, never retried)

    void FreeBlurView()
    {
        if (g_blur)
        {
            g_blur->Release();
            g_blur = nullptr;
        }

        g_blurLevel = -1;
    }

    void Free()
    {
        FreeBlurView();

        if (g_all)
        {
            g_all->Release();
            g_all = nullptr;
        }

        if (g_texture)
        {
            g_texture->Release();
            g_texture = nullptr;
        }

        g_desc = {};
        g_levels = 0;
        g_haveFrame = false;
    }

    bool Make(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& back)
    {
        UINT support = 0;

        if (FAILED(device->CheckFormatSupport(back.Format, &support)) || !(support & D3D11_FORMAT_SUPPORT_MIP_AUTOGEN) ||
            !(support & D3D11_FORMAT_SUPPORT_RENDER_TARGET))
        {
            g_unsupported = true;
            return false;
        }

        // down to about 1/64 of the screen
        UINT levels = 1;
        for (UINT size = std::max(back.Width, back.Height); size > 16 && levels < 7; size >>= 1)
            ++levels;

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = back.Width;
        desc.Height = back.Height;
        desc.MipLevels = levels;
        desc.ArraySize = 1;
        desc.Format = back.Format;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

        if (FAILED(device->CreateTexture2D(&desc, nullptr, &g_texture)))
            return false;

        if (FAILED(device->CreateShaderResourceView(g_texture, nullptr, &g_all)))
        {
            Free();
            return false;
        }

        g_desc = back;
        g_levels = levels;
        return true;
    }

    // the mip the blur draws from: strength 1 - 4 -> about 1/8 - 1/32 of the screen (a 1080p one: 240 - 60 px tall)
    bool MakeBlurView(ID3D11Device* device)
    {
        const int level = std::clamp(2 + g_strength, 1, static_cast<int>(g_levels) - 1);

        if (g_blur && level == g_blurLevel)
            return true;

        FreeBlurView();
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = g_desc.Format;
        view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MostDetailedMip = static_cast<UINT>(level);
        view.Texture2D.MipLevels = 1;

        if (FAILED(device->CreateShaderResourceView(g_texture, &view, &g_blur)))
            return false;

        g_blurLevel = level;
        return true;
    }
}

void Backdrop::SetWanted(bool on, int strength)
{
    g_wanted = on;
    g_strength = std::clamp(strength, 1, 4);
}

void Backdrop::Capture(IDXGISwapChain* swapChain, ID3D11Device* device, ID3D11DeviceContext* context)
{
    g_haveFrame = false;

    if (!g_wanted || g_unsupported || !swapChain || !device || !context)
    {
        if (g_texture && !g_wanted)
            Free();
        return;
    }

    ID3D11Texture2D* back = nullptr;
    if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back))) || !back)
        return;

    D3D11_TEXTURE2D_DESC desc{};
    back->GetDesc(&desc);

    if (g_texture && (g_desc.Width != desc.Width || g_desc.Height != desc.Height || g_desc.Format != desc.Format))
        Free();

    if ((g_texture || Make(device, desc)) && MakeBlurView(device))
    {
        if (desc.SampleDesc.Count > 1)
            context->ResolveSubresource(g_texture, 0, back, 0, desc.Format);
        else
            context->CopySubresourceRegion(g_texture, 0, 0, 0, 0, back, 0, nullptr);

        context->GenerateMips(g_all);
        g_haveFrame = true;
    }

    back->Release();
}

bool Backdrop::Ready()
{
    return g_haveFrame && g_blur;
}

bool Backdrop::Draw(ImDrawList* draw, const ImVec2& min, const ImVec2& max, float rounding)
{
    if (!Ready() || !draw)
        return false;

    const ImVec2 display = ImGui::GetIO().DisplaySize;

    if (display.x < 1.0f || display.y < 1.0f)
        return false;

    // the window's part of the frame, drawn four times half a blur-texel apart (alpha 1, 1/2, 1/3, 1/4: their average) -
    // the mip's blockiness smoothed out
    const ImTextureID texture = static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(g_blur));
    const ImVec2 uvMin(min.x / display.x, min.y / display.y);
    const ImVec2 uvMax(max.x / display.x, max.y / display.y);
    const float texelX = static_cast<float>(1u << g_blurLevel) / static_cast<float>(std::max(1u, g_desc.Width));
    const float texelY = static_cast<float>(1u << g_blurLevel) / static_cast<float>(std::max(1u, g_desc.Height));
    const ImVec2 offsets[4] = { ImVec2(-0.5f, -0.5f), ImVec2(0.5f, 0.5f), ImVec2(0.5f, -0.5f), ImVec2(-0.5f, 0.5f) };

    for (int i = 0; i < 4; ++i)
    {
        const ImVec2 shift(offsets[i].x * texelX, offsets[i].y * texelY);
        const int alpha = static_cast<int>(255.0f / static_cast<float>(i + 1) + 0.5f);
        draw->AddImageRounded(ImTextureRef(texture), min, max, ImVec2(uvMin.x + shift.x, uvMin.y + shift.y),
            ImVec2(uvMax.x + shift.x, uvMax.y + shift.y), IM_COL32(255, 255, 255, alpha), rounding);
    }

    return true;
}

void Backdrop::Release()
{
    Free();
}
