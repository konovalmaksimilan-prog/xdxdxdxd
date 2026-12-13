#include "stretch.h"

#include <d3d11.h>
#include <dxgi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../config/config.h"
#include "../../../../external/imgui/imgui.h"

namespace
{
    // render thread only (Present and Menu::render run there)
    ID3D11Texture2D* g_copy = nullptr;
    ID3D11ShaderResourceView* g_view = nullptr;
    D3D11_TEXTURE2D_DESC g_desc{};
    bool g_haveFrame = false;     // this frame's copy is in g_copy

    void Free()
    {
        if (g_view)
        {
            g_view->Release();
            g_view = nullptr;
        }

        if (g_copy)
        {
            g_copy->Release();
            g_copy = nullptr;
        }

        g_desc = {};
        g_haveFrame = false;
    }

    bool Make(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& back)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = back.Width;
        desc.Height = back.Height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = back.Format;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        if (FAILED(device->CreateTexture2D(&desc, nullptr, &g_copy)))
            return false;

        if (FAILED(device->CreateShaderResourceView(g_copy, nullptr, &g_view)))
        {
            Free();
            return false;
        }

        g_desc = back;
        return true;
    }

    float Wanted()
    {
        return std::clamp(Config::menu.aspectRatio, 0.5f, 3.0f);
    }
}

void Stretch::Capture(IDXGISwapChain* swapChain, ID3D11Device* device, ID3D11DeviceContext* context)
{
    g_haveFrame = false;

    if (!Config::menu.aspectRatioOn || !swapChain || !device || !context)
    {
        if (g_copy)
            Free();
        return;
    }

    ID3D11Texture2D* back = nullptr;
    if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back))) || !back)
        return;

    D3D11_TEXTURE2D_DESC desc{};
    back->GetDesc(&desc);

    // the same shape as the screen: nothing to stretch
    const float screen = desc.Height ? static_cast<float>(desc.Width) / static_cast<float>(desc.Height) : 0.0f;

    if (screen > 0.0f && std::abs(screen - Wanted()) > 0.005f)
    {
        if (g_copy && (g_desc.Width != desc.Width || g_desc.Height != desc.Height || g_desc.Format != desc.Format))
            Free();

        if (g_copy || Make(device, desc))
        {
            if (desc.SampleDesc.Count > 1)
                context->ResolveSubresource(g_copy, 0, back, 0, desc.Format);
            else
                context->CopyResource(g_copy, back);

            g_haveFrame = true;
        }
    }

    back->Release();
}

void Stretch::Draw()
{
    if (!g_haveFrame || !g_view || !g_desc.Height)
        return;

    // the middle of the frame with the picked shape, spread over the screen: narrower -> stretched sideways, wider ->
    // stretched up and down
    const float screen = static_cast<float>(g_desc.Width) / static_cast<float>(g_desc.Height);
    const float wanted = Wanted();
    ImVec2 uvMin(0.0f, 0.0f), uvMax(1.0f, 1.0f);

    if (wanted < screen)
    {
        const float share = wanted / screen;
        uvMin.x = 0.5f - share * 0.5f;
        uvMax.x = 0.5f + share * 0.5f;
    }
    else
    {
        const float share = screen / wanted;
        uvMin.y = 0.5f - share * 0.5f;
        uvMax.y = 0.5f + share * 0.5f;
    }

    const ImTextureID texture = static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(g_view));
    ImGui::GetBackgroundDrawList()->AddImage(ImTextureRef(texture), ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize, uvMin, uvMax);
}

void Stretch::Release()
{
    Free();
}
