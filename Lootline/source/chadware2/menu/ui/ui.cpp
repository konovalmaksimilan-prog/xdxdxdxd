#include "ui.h"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../brand.h"
#include "../menu.h"
#include "../../../../external/imgui/imgui_internal.h"   // ImTextCharFromUtf8 (SpacedText)
#include "../../../../external/imgui/imgui_stdlib.h"

using UiScale::S;

namespace
{
    // "Add to Inventory##add" -> the translated "Add to Inventory"
    std::string Visible(const char* label)
    {
        if (!label)
            return {};

        const char* end = std::strstr(label, "##");
        const std::string text = end ? std::string(label, end) : std::string(label);
        return tr(text.c_str());   // copied before `text` goes away
    }

    ImVec2 TextSize(ImFont* font, float size, const char* text)
    {
        return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
    }

    ImVec2 Add(const ImVec2& a, const ImVec2& b)
    {
        return ImVec2(a.x + b.x, a.y + b.y);
    }

    float Lerp(float a, float b, float t)
    {
        return a + (b - a) * t;
    }

    ImU32 Mix(ImU32 a, ImU32 b, float t)
    {
        const ImVec4 x = ImGui::ColorConvertU32ToFloat4(a);
        const ImVec4 y = ImGui::ColorConvertU32ToFloat4(b);
        return ImGui::ColorConvertFloat4ToU32(ImVec4(Lerp(x.x, y.x, t), Lerp(x.y, y.y, t), Lerp(x.z, y.z, t), Lerp(x.w, y.w, t)));
    }

    // Smoothly moves a stored value toward `target` (hover / toggle animations).
    float Animate(ImGuiID id, float target, float speed = 14.0f)
    {
        ImGuiStorage* storage = ImGui::GetStateStorage();
        float value = storage->GetFloat(id, target);
        value = Lerp(value, target, std::min(1.0f, ImGui::GetIO().DeltaTime * speed));

        if (std::fabs(value - target) < 0.002f)
            value = target;

        storage->SetFloat(id, value);
        return value;
    }

    void Star(ImDrawList* draw, const ImVec2& center, float radius, ImU32 color)
    {
        ImVec2 points[10];

        for (int i = 0; i < 10; ++i)
        {
            constexpr float PI = 3.14159265358979f;
            const float angle = -PI * 0.5f + i * PI / 5.0f;
            const float r = (i % 2 == 0) ? radius : radius * 0.43f;
            points[i] = ImVec2(center.x + std::cos(angle) * r, center.y + std::sin(angle) * r);
        }

        draw->AddConcavePolyFilled(points, 10, color);
    }

    std::string FontPath(const char* file)
    {
        char windows[MAX_PATH]{};

        if (!GetWindowsDirectoryA(windows, MAX_PATH))
            return {};

        std::string path = std::string(windows) + "\\Fonts\\" + file;
        return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES ? path : std::string();
    }

    // Latin-1, Cyrillic, dashes / quotes, ™, arrows, ● ○, ★
    const ImWchar* TextRanges()
    {
        static const ImWchar ranges[] = { 0x0020, 0x00FF, 0x0400, 0x052F, 0x2010, 0x2027, 0x2122, 0x2122, 0x2190, 0x2193,
            0x25CB, 0x25CF, 0x2605, 0x2606, 0 };
        return ranges;
    }

    ImFont* AddTextFont(ImGuiIO& io, const char* file, bool bold, float size, bool icons)
    {
        ImFont* font = nullptr;
        const std::string path = FontPath(file);

        if (!path.empty())
        {
            ImFontConfig cfg{};
            cfg.OversampleH = cfg.OversampleV = 2;
            snprintf(cfg.Name, sizeof(cfg.Name), "%s, %.0fpx", file, size);
            cfg.GlyphExcludeRanges = PrivateUseRange();   // the icons (merged below) own that range
            font = io.Fonts->AddFontFromFileTTF(path.c_str(), size, &cfg, TextRanges());
        }

        if (!font)   // no Windows font: the built-in Outfit
            font = bold ? AddOutfitBold(io, size, false, size, "Outfit Bold") : AddOutfitRegular(io, size, false, size, "Outfit Regular");

        MergeCyrillic(io, font, size, bold);   // Cyrillic for Outfit; ★ ™ ● ○ from Segoe UI Symbol for all

        if (icons)
            MergeMaterialSymbols(io, font, size);

        return font;
    }
}

ImU32 UI::WithAlpha(ImU32 color, float alpha)
{
    const ImU32 a = static_cast<ImU32>(std::clamp(alpha, 0.0f, 1.0f) * ((color >> IM_COL32_A_SHIFT) & 0xFF));
    return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
}

namespace
{
    // The stock ImGui widgets' colours from Col (text inputs, combos, popups, scroll bars): ApplyStyle and SetTheme.
    void ApplyColours()
    {
        using namespace UI;
        ImVec4* c = ImGui::GetStyle().Colors;
        const auto v = [](ImU32 color) { return ImGui::ColorConvertU32ToFloat4(color); };

        c[ImGuiCol_Text] = v(Col::Text);
        c[ImGuiCol_TextDisabled] = v(Col::TextDim);
        c[ImGuiCol_WindowBg] = BlurBehind ? ImVec4(0, 0, 0, 0) : v(Col::Background);   // blurred: the menu draws it
        c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_PopupBg] = v(Col::Popup);   // popups solid (see-through themes' surfaces aren't)
        c[ImGuiCol_Border] = v(Col::Border);
        c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_FrameBg] = v(Col::Raised);
        c[ImGuiCol_FrameBgHovered] = v(Col::Hover);
        c[ImGuiCol_FrameBgActive] = v(Col::Hover);
        c[ImGuiCol_TitleBg] = v(Col::Header);
        c[ImGuiCol_TitleBgActive] = v(Col::Header);
        c[ImGuiCol_TitleBgCollapsed] = v(Col::Header);
        c[ImGuiCol_MenuBarBg] = v(Col::Header);
        c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab] = v(Col::Border);
        c[ImGuiCol_ScrollbarGrabHovered] = v(Col::Hover);
        c[ImGuiCol_ScrollbarGrabActive] = v(Col::Accent);
        c[ImGuiCol_CheckMark] = v(Col::Accent);
        c[ImGuiCol_SliderGrab] = v(Col::Accent);
        c[ImGuiCol_SliderGrabActive] = v(Col::AccentHot);
        c[ImGuiCol_Button] = v(Col::Raised);
        c[ImGuiCol_ButtonHovered] = v(Col::Hover);
        c[ImGuiCol_ButtonActive] = v(Col::Border);
        c[ImGuiCol_Header] = v(WithAlpha(Col::Accent, 0.22f));
        c[ImGuiCol_HeaderHovered] = v(Col::Hover);
        c[ImGuiCol_HeaderActive] = v(WithAlpha(Col::Accent, 0.35f));
        c[ImGuiCol_Separator] = v(Col::Border);
        c[ImGuiCol_SeparatorHovered] = v(Col::Accent);
        c[ImGuiCol_SeparatorActive] = v(Col::Accent);
        c[ImGuiCol_ResizeGrip] = v(WithAlpha(Col::Accent, 0.25f));
        c[ImGuiCol_ResizeGripHovered] = v(WithAlpha(Col::Accent, 0.6f));
        c[ImGuiCol_ResizeGripActive] = v(Col::Accent);
        c[ImGuiCol_TextSelectedBg] = v(WithAlpha(Col::Accent, 0.35f));
        c[ImGuiCol_NavHighlight] = v(Col::Accent);
        c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.55f);
    }
}

// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
// fonts / style
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

void UI::LoadFonts()
{
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    constexpr float TEXT = 17.0f;
    FontText = AddTextFont(io, "segoeui.ttf", false, TEXT, true);
    FontSemibold = AddTextFont(io, "seguisb.ttf", true, TEXT, true);
    FontHeading = AddTextFont(io, "bahnschrift.ttf", true, 22.0f, false);

    if (!FontHeading)
        FontHeading = FontSemibold;

    // XP / CS 1.6: Tahoma, with the icons like the others (no Tahoma on this Windows: they keep Segoe UI)
    FontRetro = FontPath("tahoma.ttf").empty() ? nullptr : AddTextFont(io, "tahoma.ttf", false, TEXT, true);
    FontRetroBold = FontPath("tahomabd.ttf").empty() ? nullptr : AddTextFont(io, "tahomabd.ttf", true, TEXT, true);
    FontTextBase = FontText;
    FontSemiboldBase = FontSemibold;
    FontHeadingBase = FontHeading;

    // what the rest of the code (icons, image helpers) knows them as
    g_FontRegular = FontText;
    g_FontBold = FontSemibold;
    g_FontContentRegular = FontText;
    g_FontContentBold = FontSemibold;
    g_FontIcons = nullptr;
    g_FontIconFallback = FontText;
    ++g_FontGeneration;

    io.FontDefault = FontText;
}

void UI::ApplyStyle()
{
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle();

    style.WindowPadding = ImVec2(0.0f, 0.0f);
    style.FramePadding = ImVec2(10.0f, 7.0f);
    style.ItemSpacing = ImVec2(8.0f, 8.0f);
    style.ItemInnerSpacing = ImVec2(6.0f, 6.0f);
    style.WindowRounding = 14.0f;
    style.ChildRounding = 10.0f;
    style.FrameRounding = 8.0f;
    style.PopupRounding = 10.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 8.0f;
    style.TabRounding = 8.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.ScrollbarSize = 9.0f;
    style.WindowMinSize = ImVec2(200.0f, 150.0f);

    ApplyColours();
}

void UI::SetAccent(ImU32 color)
{
    color |= IM_COL32_A_MASK;

    if (color == Col::Accent)
        return;

    Col::Accent = color;
    Col::AccentHot = Mix(color, IM_COL32(255, 255, 255, 255), 0.22f);

    // text on it: dark on a light accent (the gold), light on a dark one
    const ImVec4 rgb = ImGui::ColorConvertU32ToFloat4(color);
    const float luminance = 0.2126f * rgb.x + 0.7152f * rgb.y + 0.0722f * rgb.z;
    Col::OnAccent = luminance > 0.5f ? IM_COL32(28, 20, 6, 255) : IM_COL32(250, 250, 252, 255);

    // the stock widgets' accent colours (ApplyStyle's), without touching the rest of the style (it's scaled)
    if (!ImGui::GetCurrentContext())
        return;

    ImVec4* c = ImGui::GetStyle().Colors;
    const auto v = [](ImU32 value) { return ImGui::ColorConvertU32ToFloat4(value); };
    c[ImGuiCol_ScrollbarGrabActive] = v(Col::Accent);
    c[ImGuiCol_CheckMark] = v(Col::Accent);
    c[ImGuiCol_SliderGrab] = v(Col::Accent);
    c[ImGuiCol_SliderGrabActive] = v(Col::AccentHot);
    c[ImGuiCol_Header] = v(WithAlpha(Col::Accent, 0.22f));
    c[ImGuiCol_HeaderActive] = v(WithAlpha(Col::Accent, 0.35f));
    c[ImGuiCol_SeparatorHovered] = v(Col::Accent);
    c[ImGuiCol_SeparatorActive] = v(Col::Accent);
    c[ImGuiCol_ResizeGrip] = v(WithAlpha(Col::Accent, 0.25f));
    c[ImGuiCol_ResizeGripHovered] = v(WithAlpha(Col::Accent, 0.6f));
    c[ImGuiCol_ResizeGripActive] = v(Col::Accent);
    c[ImGuiCol_TextSelectedBg] = v(WithAlpha(Col::Accent, 0.35f));
    c[ImGuiCol_NavHighlight] = v(Col::Accent);
}

// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
// Aurora
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

UI::Palette UI::ThemePalette(int theme, ImU32 main, float opacity)
{
    main |= IM_COL32_A_MASK;
    opacity = std::clamp(opacity, 0.4f, 1.0f);
    ImVec4 m = ImGui::ColorConvertU32ToFloat4(main);

    if (std::max(m.x, std::max(m.y, m.z)) <= 0.001f)
        m = ImVec4(0.14f, 0.14f, 0.17f, 1.0f);   // black: a neutral dark grey

    const bool light = 0.2126f * m.x + 0.7152f * m.y + 0.0722f * m.z >= 0.58f;
    const ImU32 base = ImGui::ColorConvertFloat4ToU32(ImVec4(m.x, m.y, m.z, 1.0f));
    constexpr ImU32 WHITE = IM_COL32(255, 255, 255, 255);
    constexpr ImU32 BLACK = IM_COL32(0, 0, 0, 255);

    // the main colour scaled as a whole (its hue and saturation stay)
    const auto tone = [&](float factor, float alpha)
    {
        return ImGui::ColorConvertFloat4ToU32(ImVec4(std::clamp(m.x * factor, 0.0f, 1.0f), std::clamp(m.y * factor, 0.0f, 1.0f),
            std::clamp(m.z * factor, 0.0f, 1.0f), std::clamp(alpha, 0.0f, 1.0f)));
    };
    // ... or moved toward white (a dark one) / black (a light one)
    const auto step = [&](float amount, float alpha) { return WithAlpha(Mix(base, light ? BLACK : WHITE, amount), alpha); };
    const float solid = std::min(1.0f, opacity + 0.06f);

    Palette p{};
    p.text = light ? IM_COL32(24, 22, 34, 255) : IM_COL32(236, 237, 241, 255);
    p.textDim = light ? IM_COL32(70, 68, 84, 255) : IM_COL32(150, 154, 168, 255);
    p.textFaint = light ? IM_COL32(110, 108, 122, 255) : IM_COL32(98, 102, 116, 255);

    switch (theme)
    {
    case THEME_AURORA:
        p.background = tone(1.0f, opacity);
        p.header = tone(1.0f, std::max(0.3f, opacity - 0.12f));
        p.panel = tone(light ? 0.70f : 1.10f, opacity);   // rows, panels, cards
        p.raised = tone(light ? 0.78f : 1.22f, solid);
        p.hover = tone(light ? 0.70f : 1.34f, 0.78f);
        p.border = tone(light ? 0.70f : 1.34f, 0.42f);
        p.text = light ? IM_COL32(24, 22, 34, 255) : IM_COL32(243, 240, 250, 255);
        p.textDim = light ? IM_COL32(62, 58, 80, 255) : IM_COL32(194, 190, 208, 255);
        p.textFaint = light ? IM_COL32(98, 94, 114, 255) : IM_COL32(126, 120, 143, 255);
        p.light = tone(light ? 0.6f : 1.6f, 0.6f);
        p.shadow = WithAlpha(BLACK, 0.4f);
        break;

    case THEME_XP:
        // the beige window, white sheets and boxes, the dark beige edges
        p.background = WithAlpha(base, opacity);
        p.header = tone(light ? 0.93f : 1.2f, opacity);
        p.panel = light ? WithAlpha(Mix(base, WHITE, 0.92f), solid) : step(0.06f, solid);
        p.raised = light ? WithAlpha(WHITE, solid) : step(0.11f, solid);
        p.hover = light ? IM_COL32(225, 236, 251, 255) : step(0.17f, 1.0f);
        p.border = light ? tone(0.73f, 1.0f) : step(0.3f, 1.0f);
        if (light)
        {
            p.text = BLACK;
            p.textDim = IM_COL32(90, 90, 90, 255);
            p.textFaint = IM_COL32(138, 138, 138, 255);
        }
        p.light = WHITE;
        p.shadow = light ? tone(0.6f, 1.0f) : WithAlpha(BLACK, 0.6f);
        break;

    case THEME_CLASSIC:
        // CS 1.6's VGUI: olive, a darker well, the bevel's lit and dark edges
        p.background = WithAlpha(base, opacity);
        p.header = WithAlpha(base, opacity);
        p.panel = tone(light ? 0.9f : 0.82f, solid);
        p.raised = tone(light ? 0.95f : 1.18f, solid);
        p.hover = tone(light ? 0.86f : 1.32f, 1.0f);
        p.border = tone(light ? 0.5f : 0.54f, 1.0f);
        p.light = Mix(base, WHITE, light ? 0.6f : 0.35f);
        p.shadow = tone(light ? 0.45f : 0.54f, 1.0f);
        if (!light)
        {
            p.text = IM_COL32(222, 216, 200, 255);
            p.textDim = IM_COL32(160, 170, 149, 255);
            p.textFaint = p.light;
        }
        break;

    case THEME_GLASS:
    {
        // see-through: the window tinted, white (black on a light one) veils for the panels
        const ImU32 veil = light ? BLACK : WHITE;
        p.background = WithAlpha(base, opacity);
        p.header = WithAlpha(base, opacity * 0.6f);
        p.panel = WithAlpha(veil, light ? 0.06f : 0.08f);
        p.raised = WithAlpha(veil, light ? 0.09f : 0.13f);
        p.hover = WithAlpha(veil, light ? 0.14f : 0.2f);
        p.border = WithAlpha(veil, light ? 0.18f : 0.24f);
        p.text = light ? IM_COL32(20, 22, 30, 255) : WHITE;
        p.textDim = WithAlpha(p.text, 0.78f);
        p.textFaint = WithAlpha(p.text, 0.52f);
        p.light = WithAlpha(veil, 0.38f);
        p.shadow = WithAlpha(BLACK, 0.25f);
        break;
    }

    default:   // Lootline: the main colour a few steps lighter (dark) / darker (light) - its own palette at the default
        p.background = WithAlpha(base, opacity);
        p.header = step(0.02f, opacity);
        p.panel = step(0.035f, opacity);
        p.raised = step(0.065f, solid);
        p.hover = step(0.10f, 1.0f);
        p.border = step(0.12f, 1.0f);
        p.light = step(0.2f, 1.0f);
        p.shadow = light ? step(0.5f, 1.0f) : IM_COL32(6, 7, 9, 255);
        break;
    }

    // popups always solid: the see-through ones over the window's own colour
    p.popup = theme == THEME_GLASS ? Mix(base, light ? BLACK : WHITE, 0.14f) | IM_COL32_A_MASK : p.raised | IM_COL32_A_MASK;
    return p;
}

void UI::SetTheme(int theme, ImU32 main, float opacity, bool blurBehind)
{
    theme = std::clamp(theme, 0, THEME_COUNT - 1);
    main |= IM_COL32_A_MASK;
    opacity = std::clamp(opacity, 0.4f, 1.0f);

    static bool applied = false;
    static int lastTheme = -1;
    static ImU32 lastMain = 0;
    static float lastOpacity = -1.0f;
    static bool lastBlur = false;

    if (applied && theme == lastTheme && main == lastMain && opacity == lastOpacity && blurBehind == lastBlur)
        return;

    applied = true;
    lastTheme = theme;
    lastMain = main;
    lastOpacity = opacity;
    lastBlur = blurBehind;
    Theme = theme;
    Aurora = theme == THEME_AURORA;
    BlurBehind = blurBehind;

    const Palette p = ThemePalette(theme, main, opacity);
    Col::Background = p.background;
    Col::Header = p.header;
    Col::Panel = p.panel;
    Col::Raised = p.raised;
    Col::Hover = p.hover;
    Col::Border = p.border;
    Col::Text = p.text;
    Col::TextDim = p.textDim;
    Col::TextFaint = p.textFaint;
    Col::Light = p.light;
    Col::Shadow = p.shadow;
    Col::Popup = p.popup;

    // XP and CS 1.6 in Tahoma (if Windows has it)
    const bool retro = theme == THEME_XP || theme == THEME_CLASSIC;
    FontText = retro && FontRetro ? FontRetro : FontTextBase;
    FontSemibold = retro && FontRetroBold ? FontRetroBold : FontSemiboldBase;
    FontHeading = retro && FontRetroBold ? FontRetroBold : FontHeadingBase;

    if (!ImGui::GetCurrentContext())
        return;

    if (FontText)
        ImGui::GetIO().FontDefault = FontText;   // from the next frame

    // the corners (the style's unscaled sizes; the UI scale baked in again)
    struct Corners { float window, child, frame, popup, scrollbar, grab, frameBorder; };
    static constexpr Corners CORNERS[THEME_COUNT] = {
        { 14.0f, 10.0f, 8.0f, 10.0f, 8.0f, 8.0f, 0.0f },    // Lootline
        { 14.0f, 10.0f, 8.0f, 10.0f, 8.0f, 8.0f, 0.0f },    // Aurora
        { 8.0f, 4.0f, 3.0f, 3.0f, 3.0f, 3.0f, 1.0f },       // XP
        { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f },       // CS 1.6
        { 22.0f, 14.0f, 10.0f, 14.0f, 8.0f, 10.0f, 0.0f },  // glass
    };
    const Corners& c = CORNERS[theme];
    ImGuiStyle& style = ImGui::GetStyle();
    UiScale::RestoreUnscaled(style);
    style.WindowRounding = c.window;
    style.ChildRounding = c.child;
    style.FrameRounding = c.frame;
    style.PopupRounding = c.popup;
    style.ScrollbarRounding = c.scrollbar;
    style.GrabRounding = c.grab;
    style.TabRounding = c.frame;
    style.FrameBorderSize = c.frameBorder;
    UiScale::CaptureAndApply(style);

    ApplyColours();
}

float UI::Round(float r)
{
    switch (Theme)
    {
    case THEME_CLASSIC: return 0.0f;
    case THEME_XP: return S(std::min(r, 3.0f));
    case THEME_GLASS: return S(r * 1.35f);
    default: return S(r);
    }
}

void UI::Bevel(ImDrawList* draw, const ImVec2& min, const ImVec2& max, bool raised)
{
    const ImU32 lit = raised ? Col::Light : Col::Shadow;
    const ImU32 dark = raised ? Col::Shadow : Col::Light;
    const float x0 = std::floor(min.x), y0 = std::floor(min.y), x1 = std::floor(max.x) - 1.0f, y1 = std::floor(max.y) - 1.0f;
    draw->AddLine(ImVec2(x0, y0), ImVec2(x1, y0), lit);
    draw->AddLine(ImVec2(x0, y0), ImVec2(x0, y1), lit);
    draw->AddLine(ImVec2(x0, y1), ImVec2(x1 + 1.0f, y1), dark);
    draw->AddLine(ImVec2(x1, y0), ImVec2(x1, y1), dark);
}

void UI::Gradient(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImU32 top, ImU32 bottom, float rounding, ImDrawFlags corners)
{
    const float height = max.y - min.y;

    if (height < 1.0f || max.x - min.x < 1.0f)
        return;

    // one rounded fill, coloured per vertex (its anti-aliased edge keeps its fade)
    const int first = draw->VtxBuffer.Size;
    draw->AddRectFilled(min, max, IM_COL32_WHITE, rounding, corners);

    for (int i = first; i < draw->VtxBuffer.Size; ++i)
    {
        ImDrawVert& vertex = draw->VtxBuffer[i];
        const float t = std::clamp((vertex.pos.y - min.y) / height, 0.0f, 1.0f);
        const float edge = static_cast<float>((vertex.col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
        vertex.col = WithAlpha(Mix(top, bottom, t), edge);
    }
}

void UI::ButtonFace(ImDrawList* draw, const ImVec2& min, const ImVec2& max, int kind, float hover, bool held, float alpha)
{
    const Kind k = static_cast<Kind>(kind);
    constexpr ImU32 WHITE = IM_COL32(255, 255, 255, 255);

    switch (Theme)
    {
    case THEME_XP:
    {
        const float r = S(3.0f);

        if (k == Kind::Primary)
        {
            // Start's green button
            Gradient(draw, min, max, WithAlpha(Mix(IM_COL32(126, 211, 106, 255), WHITE, 0.18f * hover), alpha),
                WithAlpha(held ? IM_COL32(40, 120, 30, 255) : IM_COL32(47, 138, 34, 255), alpha), r);
            draw->AddRect(min, max, WithAlpha(IM_COL32(30, 90, 20, 255), alpha), r);
            draw->AddLine(ImVec2(min.x + r, min.y + 1.0f), ImVec2(max.x - r, min.y + 1.0f), WithAlpha(IM_COL32(255, 255, 255, 130), alpha));
        }
        else if (k == Kind::Ghost)
        {
            if (hover > 0.01f)
            {
                draw->AddRectFilled(min, max, WithAlpha(Col::Hover, alpha * hover), r);
                draw->AddRect(min, max, WithAlpha(Col::Accent, alpha * hover * 0.5f), r);
            }
        }
        else
        {
            Gradient(draw, min, max, WithAlpha(held ? IM_COL32(227, 227, 219, 255) : WHITE, alpha),
                WithAlpha(held ? IM_COL32(239, 238, 232, 255) : IM_COL32(214, 208, 197, 255), alpha), r);
            draw->AddRect(min, max, WithAlpha(k == Kind::Danger ? Col::Danger : IM_COL32(0, 60, 116, 255), alpha), r);

            if (hover > 0.01f && !held)   // XP's orange glow round the button you point at
                draw->AddRect(ImVec2(min.x + 1.0f, min.y + 1.0f), ImVec2(max.x - 1.0f, max.y - 1.0f),
                    WithAlpha(IM_COL32(248, 179, 60, 255), alpha * hover), r, 0, 2.0f);
        }
        break;
    }

    case THEME_CLASSIC:
    {
        ImU32 fill = Mix(Col::Background, Col::Raised, hover);

        if (k == Kind::Primary)
            fill = Mix(Col::Background, Col::Accent, 0.16f + 0.1f * hover);
        else if (k == Kind::Danger)
            fill = Mix(Col::Background, Col::Danger, 0.18f + 0.1f * hover);
        else if (k == Kind::Ghost)
            fill = hover > 0.01f ? WithAlpha(Col::Raised, hover) : 0;

        if (fill)
            draw->AddRectFilled(min, max, WithAlpha(fill, alpha));

        if (k != Kind::Ghost || hover > 0.01f)
            Bevel(draw, min, max, !held);
        break;
    }

    case THEME_GLASS:
    {
        const float r = (max.y - min.y) * 0.5f;   // a pill

        if (k == Kind::Primary)
        {
            if (hover > 0.01f)
                draw->AddRect(ImVec2(min.x - S(2.0f), min.y - S(2.0f)), ImVec2(max.x + S(2.0f), max.y + S(2.0f)),
                    WithAlpha(Col::Accent, 0.3f * hover * alpha), r + S(2.0f), 0, S(2.0f));
            draw->AddRectFilled(min, max, WithAlpha(Mix(Col::Accent, Col::AccentHot, hover), alpha), r);
        }
        else if (k == Kind::Danger)
        {
            draw->AddRectFilled(min, max, WithAlpha(Col::Danger, (0.2f + 0.16f * hover) * alpha), r);
            draw->AddRect(min, max, WithAlpha(Col::Danger, 0.75f * alpha), r);
        }
        else if (k == Kind::Ghost)
        {
            if (hover > 0.01f)
                draw->AddRectFilled(min, max, WithAlpha(Col::Hover, hover * alpha), r);
        }
        else
        {
            draw->AddRectFilled(min, max, WithAlpha(Mix(Col::Raised, Col::Hover, hover), alpha), r);
            draw->AddRect(min, max, WithAlpha(Col::Border, alpha), r);
            draw->AddLine(ImVec2(min.x + r, min.y + 1.0f), ImVec2(max.x - r, min.y + 1.0f), WithAlpha(Col::Light, alpha));
        }
        break;
    }

    default:
        break;
    }
}

namespace
{
    // Aurora's effects' clock: the seconds that ran while things may move (reduced motion stops it). Once per frame.
    float EffectTime()
    {
        static int frame = -1;
        static float time = 0.0f;

        if (ImGui::GetFrameCount() != frame)
        {
            frame = ImGui::GetFrameCount();

            if (!UI::ReducedMotion)
                time += std::min(ImGui::GetIO().DeltaTime, 0.1f);
        }

        return time;
    }
}

void UI::Sheen(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImGuiID id, bool hovered, float rounding)
{
    if (ReducedMotion || !draw)
        return;

    // once per hover: the band crosses in ~0.36 s
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID wasKey = id ^ 0x5EE17A11u;
    const ImGuiID progressKey = id ^ 0x5EE17A12u;
    float progress = storage->GetFloat(progressKey, 1.0f);

    if (hovered && !storage->GetBool(wasKey, false))
        progress = 0.0f;

    storage->SetBool(wasKey, hovered);

    if (progress >= 1.0f)
        return;

    const float height = max.y - min.y;
    const float travel = (max.x - min.x) + height * 2.0f;
    const float x = min.x - height + progress * travel;
    const float top = min.y + S(2.0f);
    const float bottom = max.y - S(2.0f);
    const auto band = [&](float left, float right, float lean, ImU32 color)
    {
        const ImVec2 points[] = { ImVec2(x + left, top), ImVec2(x + right, top), ImVec2(x + right - lean, bottom), ImVec2(x + left - lean, bottom) };
        draw->AddConvexPolyFilled(points, 4, color);
    };

    // clipped inside the box, out of its rounded corners (a square clip showed the band's corners past them)
    const float lean = S(30.0f);
    const float inset = std::max(S(2.0f), rounding < 0.0f ? S(8.0f) : rounding);
    draw->PushClipRect(ImVec2(min.x + inset, min.y + S(2.0f)), ImVec2(max.x - inset, max.y - S(2.0f)), true);
    band(0.0f, S(40.0f), lean, WithAlpha(Col::Accent, 0.32f));
    band(S(13.0f), S(27.0f), lean, WithAlpha(Mix(Col::Accent, IM_COL32_WHITE, 0.7f), 0.5f));
    band(S(18.0f), S(22.0f), lean, WithAlpha(IM_COL32_WHITE, 0.75f));
    draw->PopClipRect();

    storage->SetFloat(progressKey, std::min(1.0f, progress + ImGui::GetIO().DeltaTime / 0.36f));
}

void UI::Stars(ImDrawList* draw, const ImVec2& min, const ImVec2& max, float density, float speed)
{
    if (!draw || density <= 0.0f)
        return;

    // the drift runs on its own clock, `speed` x the time: a new speed doesn't make the stars jump
    static int frame = -1;
    static float drift = 0.0f;

    if (ImGui::GetFrameCount() != frame)
    {
        frame = ImGui::GetFrameCount();

        if (!ReducedMotion)
            drift += std::min(ImGui::GetIO().DeltaTime, 0.1f) * std::clamp(speed, 0.05f, 5.0f);
    }

    // the same stars every frame (a fixed hash per star), each drifting on its own slow loop and twinkling
    const auto random01 = [](int seed)
    {
        const float value = std::sin(static_cast<float>(seed) * 12.9898f + 78.233f) * 43758.5453f;
        return value - std::floor(value);
    };

    const float width = max.x - min.x;
    const float height = max.y - min.y;
    const float time = EffectTime();   // the twinkle
    const int count = std::clamp(static_cast<int>(density * 420.0f * (width * height) / (868.0f * 612.0f)), 0, 900);

    draw->PushClipRect(min, max, true);

    const ImU32 starColor = Mix(Col::Accent, IM_COL32_WHITE, std::clamp(StarWhite, 0.0f, 1.0f));
    const float twinkle = std::clamp(StarTwinkle, 0.0f, 2.0f);

    for (int i = 0; i < count; ++i)
    {
        const float size = S(1.8f + random01(i * 7 + 41) * 2.6f) * std::clamp(StarSize, 0.4f, 2.5f);
        const float x = min.x + random01(i * 3 + 11) * width + std::sin(drift * 0.043f + i * 1.77f) * S(23.0f) + std::cos(drift * 0.027f + i * 2.91f) * S(8.0f);
        const float y = min.y + random01(i * 5 + 29) * height + std::cos(drift * 0.038f + i * 2.11f) * S(18.0f) + std::sin(drift * 0.023f + i * 0.93f) * S(7.0f);
        const float pulse = std::clamp(1.0f - 0.36f * twinkle * (0.5f - 0.5f * std::sin(time * 0.22f * (0.6f + twinkle) + i * 1.37f)), 0.0f, 1.0f);
        const ImU32 color = WithAlpha(starColor, (0.12f + random01(i * 11 + 67) * 0.56f) * pulse);

        // a four-pointed sparkle: two thin diamonds crossing
        const ImVec2 c(x, y);
        const float thin = size * 0.22f;
        const ImVec2 vertical[] = { ImVec2(c.x, c.y - size), ImVec2(c.x + thin, c.y), ImVec2(c.x, c.y + size), ImVec2(c.x - thin, c.y) };
        const ImVec2 horizontal[] = { ImVec2(c.x - size, c.y), ImVec2(c.x, c.y - thin), ImVec2(c.x + size, c.y), ImVec2(c.x, c.y + thin) };
        draw->AddConvexPolyFilled(vertical, 4, color);
        draw->AddConvexPolyFilled(horizontal, 4, color);
    }

    // a shooting star now and then: a bright head with a fading tail, across a random stretch of sky in ~0.9 s
    if (ShootingStars && !ReducedMotion)
    {
        const float period = 6.0f / std::clamp(ShootingRate, 0.2f, 5.0f);
        const int which = static_cast<int>(time / period);
        const float age = time - which * period;
        constexpr float life = 0.9f;

        if (age < life)
        {
            const float sx = min.x + width * (0.1f + random01(which * 13 + 7) * 0.7f);
            const float sy = min.y + height * (0.05f + random01(which * 17 + 3) * 0.35f);
            const float angle = 0.35f + random01(which * 19 + 5) * 0.5f;   // down and to the right
            const float length = width * (0.25f + random01(which * 23 + 1) * 0.2f);
            const ImVec2 dir(std::cos(angle), std::sin(angle));
            const float u = age / life;
            const ImVec2 head(sx + dir.x * length * u, sy + dir.y * length * u);
            const float fade = std::sin(u * 3.14159f);
            const float tail = length * 0.35f;

            for (int segment = 0; segment < 12; ++segment)
            {
                const float a = static_cast<float>(segment) / 12.0f;
                const float b = static_cast<float>(segment + 1) / 12.0f;
                const ImVec2 p0(head.x - dir.x * tail * a, head.y - dir.y * tail * a);
                const ImVec2 p1(head.x - dir.x * tail * b, head.y - dir.y * tail * b);
                draw->AddLine(p0, p1, WithAlpha(starColor, (1.0f - a) * 0.85f * fade), S(2.2f) * (1.0f - a * 0.7f));
            }

            draw->AddCircleFilled(head, S(2.6f), WithAlpha(IM_COL32_WHITE, 0.9f * fade));
            draw->AddCircleFilled(head, S(6.0f), WithAlpha(starColor, 0.25f * fade));
        }
    }

    draw->PopClipRect();
}

void UI::GodRays(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImU32 tint)
{
    if (!draw)
        return;

    // broad shafts from the top edge (its middle or a corner), each a fan of nested see-through layers (soft edges),
    // breathing and swaying on their own clock (RaySpeed); sized for the window (k: its width against the 900 px it was
    // drawn for). A soft glow where they start, dust drifting down through them.
    static int frame = -1;
    static float clock = 0.0f;

    if (ImGui::GetFrameCount() != frame)
    {
        frame = ImGui::GetFrameCount();

        if (!ReducedMotion)
            clock += std::min(ImGui::GetIO().DeltaTime, 0.1f) * std::clamp(RaySpeed, 0.0f, 3.0f);
    }

    const float time = clock;
    const ImVec4 color = ImGui::ColorConvertU32ToFloat4(tint);
    const float k = (max.x - min.x) / 900.0f;
    const float sourceFraction = RaySource == 0 ? 0.12f : RaySource == 2 ? 0.88f : 0.5f;
    const float sourceX = min.x + (max.x - min.x) * sourceFraction;
    const float lean = ((min.x + max.x) * 0.5f - sourceX) * 0.7f;   // from a corner the fan leans toward the middle
    const int count = std::clamp(RayCount, 1, 9);
    const float strength = std::clamp(RayStrength, 0.2f, 3.0f);
    const float widthScale = std::clamp(RayWidth, 0.4f, 2.5f);
    const float spread = count > 1 ? 4.0f / static_cast<float>(count - 1) : 0.0f;   // the five-ray fan's width, whatever the count

    draw->PushClipRect(min, max, true);

    if (RayGlow)
    {
        // many faint discs stacked (a smooth falloff, no visible rings), breathing with the rays
        const float breath = 0.85f + 0.15f * std::sin(time * 0.5f);

        for (int ring = 16; ring >= 1; --ring)
        {
            const float radius = S(11.0f) * ring * widthScale;
            const float alpha = std::min(1.0f, 0.0065f * strength * breath);
            draw->AddCircleFilled(ImVec2(sourceX, min.y), radius, ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, alpha)), 48);
        }
    }

    for (int index = 0; index < count; ++index)
    {
        const float beam = (static_cast<float>(index) - (count - 1) * 0.5f) * spread;
        const float brightness = 0.28f + 0.72f * (0.5f + 0.5f * std::sin(time * 0.72f + beam * 0.83f + index));
        const float sway = std::sin(time * 0.20f + beam * 0.61f + index * 0.4f) * 24.0f * k;
        const float pulse = 0.94f + 0.06f * std::sin(time * 0.37f + beam);
        const float topCenter = sourceX + beam * S(38.0f) * widthScale + sway * 0.28f;
        const float bottomCenter = sourceX + lean + beam * 140.0f * k + sway;

        for (int layer = 8; layer >= 0; --layer)
        {
            const float softness = 1.0f - layer / 9.0f;
            const float topHalf = S(13.0f + layer * 9.0f) * pulse * widthScale;
            const float bottomHalf = (28.0f + layer * 25.0f) * k * pulse * widthScale;
            const float alpha = std::min(1.0f, (0.7f + softness * 5.5f) * brightness * strength / 255.0f);
            const ImVec2 points[] = { ImVec2(topCenter - topHalf, min.y), ImVec2(topCenter + topHalf, min.y),
                ImVec2(bottomCenter + bottomHalf, max.y), ImVec2(bottomCenter - bottomHalf, max.y) };
            draw->AddConvexPolyFilled(points, 4, ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, alpha)));
        }

        // dust: motes sliding down the beam, each on its own loop, brightest in its middle
        if (RayDust)
        {
            for (int mote = 0; mote < 9; ++mote)
            {
                const float seed = static_cast<float>(index * 31 + mote * 7);
                const float v = std::fmod(time * (0.035f + 0.02f * std::fmod(seed * 0.37f, 1.0f)) + std::fmod(seed * 0.618f, 1.0f), 1.0f);
                const float across = std::sin(seed * 12.9898f) * 0.5f;   // -0.5 .. 0.5 of the beam's width
                const float centre = topCenter + (bottomCenter - topCenter) * v;
                const float half = (S(13.0f) + (28.0f * k - S(13.0f)) * v) * widthScale * 2.2f;
                const ImVec2 at(centre + across * half + std::sin(time * 0.9f + seed) * S(3.0f), min.y + (max.y - min.y) * v);
                const float glow = std::sin(v * 3.14159f) * 0.55f * std::min(1.5f, strength);
                draw->AddCircleFilled(at, S(1.3f), ImGui::ColorConvertFloat4ToU32(ImVec4(1.0f, 1.0f, 1.0f, glow)), 8);
            }
        }
    }

    draw->PopClipRect();
}

void UI::NorthernLights(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImU32 first, ImU32 second)
{
    const float width = max.x - min.x;
    const float height = max.y - min.y;

    if (!draw || width <= 0.0f || height <= 0.0f)
        return;

    // two curtains: thin columns across the width, each lit at its wavy top edge and fading out downward; the brighter
    // folds and the waves travel slowly (LightsSpeed, on their own clock). The columns' own streaks are what a real
    // aurora looks like.
    static int frame = -1;
    static float clock = 0.0f;

    if (ImGui::GetFrameCount() != frame)
    {
        frame = ImGui::GetFrameCount();

        if (!ReducedMotion)
            clock += std::min(ImGui::GetIO().DeltaTime, 0.1f) * std::clamp(LightsSpeed, 0.0f, 3.0f);
    }

    const float time = clock;
    const float step = std::max(2.0f, S(6.0f));

    draw->PushClipRect(min, max, true);

    for (int curtain = 0; curtain < 2; ++curtain)
    {
        const ImU32 color = curtain == 0 ? first : second;
        const float base = min.y + height * (curtain == 0 ? 0.12f : 0.24f);
        const float tall = height * (curtain == 0 ? 0.42f : 0.34f);
        const float strength = std::min(1.0f, (curtain == 0 ? 0.17f : 0.12f) * std::clamp(LightsStrength, 0.2f, 3.0f));

        for (float x = min.x; x < max.x; x += step)
        {
            const float u = (x - min.x) / width;
            const float wave = std::sin(u * 6.2f + time * 0.35f + curtain * 2.1f) * 0.5f + std::sin(u * 13.7f - time * 0.23f + curtain) * 0.25f;
            const float top = base + wave * height * 0.08f;
            const float fold = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(u * 9.0f + time * 0.5f + curtain * 1.3f));
            const ImU32 lit = WithAlpha(color, strength * fold);
            const ImU32 clear = WithAlpha(color, 0.0f);
            const float right = std::min(x + step + 0.5f, max.x);

            draw->AddRectFilledMultiColor(ImVec2(x, top - S(12.0f)), ImVec2(right, top), clear, clear, lit, lit);
            draw->AddRectFilledMultiColor(ImVec2(x, top), ImVec2(right, top + tall), lit, lit, clear, clear);
        }
    }

    draw->PopClipRect();
}

float UI::SpacedText(ImDrawList* draw, ImFont* font, float size, const ImVec2& pos, ImU32 color, const char* text, float spacing)
{
    if (!font || !text)
        return 0.0f;

    float x = 0.0f;
    const char* end = text + std::strlen(text);

    for (const char* p = text; p < end;)
    {
        unsigned int codepoint = 0;
        const int length = std::max(1, ImTextCharFromUtf8(&codepoint, p, end));
        const float advance = font->CalcTextSizeA(size, FLT_MAX, 0.0f, p, p + length).x;

        if (draw)
            draw->AddText(font, size, ImVec2(pos.x + x, pos.y), color, p, p + length);

        x += advance + (p + length < end ? spacing : 0.0f);
        p += length;
    }

    return x;
}

namespace
{
    // XP / CS 1.6: a check box at `min` (side x side): XP's white box with the green tick, CS 1.6's sunken well
    void CheckBox(ImDrawList* draw, const ImVec2& min, float side, float on, bool hovered, float alpha)
    {
        using namespace UI;
        const ImVec2 max(min.x + side, min.y + side);

        if (Theme == THEME_XP)
        {
            Gradient(draw, min, max, WithAlpha(hovered ? IM_COL32(255, 240, 207, 255) : IM_COL32(220, 220, 215, 255), alpha),
                WithAlpha(IM_COL32(255, 255, 255, 255), alpha), 0.0f);
            draw->AddRect(min, max, WithAlpha(IM_COL32(28, 81, 128, 255), alpha));
        }
        else
        {
            draw->AddRectFilled(min, max, WithAlpha(Col::Panel, alpha));
            Bevel(draw, min, max, false);
        }

        if (on > 0.01f)
        {
            const ImU32 tick = WithAlpha(Theme == THEME_XP ? IM_COL32(33, 161, 33, 255) : Col::Accent, alpha * on);
            const ImVec2 points[] = { ImVec2(min.x + side * 0.22f, min.y + side * 0.52f), ImVec2(min.x + side * 0.42f, min.y + side * 0.72f),
                ImVec2(min.x + side * 0.78f, min.y + side * 0.28f) };
            draw->AddPolyline(points, 3, tick, 0, std::max(1.5f, side * 0.15f));
        }
    }

    // the box of a number field / the search line: XP's white field, CS 1.6's sunken well, the others' rounded fill
    void FieldBox(ImDrawList* draw, const ImVec2& min, const ImVec2& max, float rounding)
    {
        using namespace UI;

        switch (Theme)
        {
        case THEME_XP:
            draw->AddRectFilled(min, max, Col::Raised);
            draw->AddRect(min, max, IM_COL32(127, 157, 185, 255));
            break;
        case THEME_CLASSIC:
            draw->AddRectFilled(min, max, Col::Panel);
            Bevel(draw, min, max, false);
            break;
        case THEME_GLASS:
            draw->AddRectFilled(min, max, Col::Raised, Round(rounding));
            draw->AddRect(min, max, Col::Border, Round(rounding));
            break;
        default:
            draw->AddRectFilled(min, max, Col::Raised, S(rounding));
            break;
        }
    }
}

bool UI::SideTab(const char* label, ImWchar icon, bool selected, float width, float height, bool iconOnly)
{
    const std::string text = Visible(label);
    const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiID id = ImGui::GetItemID();
    const float hover = Animate(id, hovered || selected ? 1.0f : 0.0f);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float rounding = S(8.0f);

    // XP (an Explorer task pane's links), CS 1.6 (bevelled buttons), glass (veiled pills): the icon, then the name
    if (Theme >= THEME_XP)
    {
        ImU32 textColor = Col::Text, iconColor = Col::Accent;

        if (Theme == THEME_XP)
        {
            // on the blue pane: white links; the page you're on a white box with its name in blue
            if (selected)
            {
                draw->AddRectFilled(min, max, Col::Raised, S(3.0f));
                draw->AddRect(min, max, Col::Border, S(3.0f));
                textColor = Mix(Col::Accent, IM_COL32(0, 0, 0, 255), 0.2f);
            }
            else
            {
                if (hover > 0.01f)
                    draw->AddRectFilled(min, max, WithAlpha(IM_COL32(255, 255, 255, 255), 0.18f * hover), S(3.0f));
                textColor = IM_COL32(255, 255, 255, 255);
                iconColor = IM_COL32(255, 255, 255, 255);
            }
        }
        else if (Theme == THEME_CLASSIC)
        {
            draw->AddRectFilled(min, max, selected ? Col::Panel : Mix(Col::Background, Col::Raised, hover * 0.6f));
            Bevel(draw, min, max, !selected);
            textColor = selected ? Col::Accent : Mix(Col::TextDim, Col::Text, hover);
            iconColor = selected ? Col::Accent : textColor;
        }
        else
        {
            const float r = Round(10.0f);
            draw->AddRectFilled(min, max, selected ? WithAlpha(Col::Text, 0.2f) : WithAlpha(Col::Text, 0.07f * hover), r);

            if (selected)
                draw->AddRect(min, max, Col::Light, r);

            textColor = selected ? Col::Text : Mix(Col::TextDim, Col::Text, hover);
            iconColor = textColor;
        }

        const float tile = height - S(10.0f);
        const ImVec2 tileMin(min.x + S(5.0f), min.y + S(5.0f));
        const ImVec2 tileMax(tileMin.x + tile, tileMin.y + tile);
        DrawCenteredIcon(draw, FontText, ImGui::GetFontSize() * 1.15f, { icon }, tileMin, tileMax, iconColor);

        if (iconOnly)
        {
            if (hovered)
                ImGui::SetTooltip("%s", text.c_str());
        }
        else
        {
            const float fontSize = ImGui::GetFontSize();
            ImFont* font = selected ? FontSemibold : FontText;
            const ImVec2 textSize = TextSize(font, fontSize, text.c_str());
            const std::string fitted = Fit(text.c_str(), font, fontSize, max.x - tileMax.x - S(18.0f));
            draw->AddText(font, fontSize, ImVec2(tileMax.x + S(8.0f), std::floor(min.y + (height - textSize.y) * 0.5f)), textColor, fitted.c_str());
        }

        Sheen(draw, min, max, id, hovered && AuroraTabSweep);
        return clicked;
    }

    // the row, lit when it's the page you're on
    draw->AddRectFilled(min, max, Mix(Col::Panel, Col::Hover, selected ? 0.85f : hover * 0.45f), rounding);
    draw->AddRect(min, max, selected ? WithAlpha(Col::Accent, 0.38f) : Col::Border, rounding);

    // the icon on its tile
    const float tile = height - S(10.0f);
    const ImVec2 tileMin(min.x + S(5.0f), min.y + S(5.0f));
    const ImVec2 tileMax(tileMin.x + tile, tileMin.y + tile);
    draw->AddRectFilled(tileMin, tileMax, selected ? Mix(Col::Hover, Col::Accent, 0.28f) : Mix(Col::Raised, Col::Hover, hover * 0.5f), S(6.0f));
    DrawCenteredIcon(draw, FontText, ImGui::GetFontSize() * 1.15f, { icon }, tileMin, tileMax,
        selected ? Col::Text : Mix(Mix(Col::TextDim, Col::Accent, 0.55f), Col::Text, hover * 0.5f));

    if (iconOnly)
    {
        if (hovered)
            ImGui::SetTooltip("%s", text.c_str());
    }
    else
    {
        const float fontSize = ImGui::GetFontSize();
        ImFont* font = selected ? FontSemibold : FontText;
        const ImVec2 textSize = TextSize(font, fontSize, text.c_str());
        const std::string fitted = Fit(text.c_str(), font, fontSize, max.x - tileMax.x - S(18.0f));
        draw->AddText(font, fontSize, ImVec2(tileMax.x + S(12.0f), std::floor(min.y + (height - textSize.y) * 0.5f)),
            selected ? Col::Text : Mix(Col::TextDim, Col::Text, hover), fitted.c_str());
    }

    Sheen(draw, min, max, id, hovered && AuroraTabSweep);
    return clicked;
}

// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
// layout
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

bool UI::BeginPanel(const char* id, const ImVec2& size, const char* title, bool scroll)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, S(16.0f, 14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, S(8.0f, 9.0f));

    ImGuiChildFlags flags = ImGuiChildFlags_AlwaysUseWindowPadding;
    if (size.y == 0.0f)
        flags |= ImGuiChildFlags_AutoResizeY;

    const ImGuiWindowFlags windowFlags = scroll ? ImGuiWindowFlags_None : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const bool open = ImGui::BeginChild(id, size, flags, windowFlags);
    ImGui::PopStyleVar(2);

    if (open && title && *title)
    {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float size12 = ImGui::GetFontSize() * 0.78f;
        const std::string text = Visible(title);

        switch (Theme)
        {
        case THEME_XP:   // a group box's blue title
            draw->AddText(FontSemibold, size12 * 1.08f, ImVec2(pos.x, pos.y), Mix(Col::Accent, IM_COL32(0, 0, 0, 255), 0.15f), text.c_str());
            break;
        case THEME_CLASSIC:   // VGUI's spaced-out heading
            SpacedText(draw, FontSemibold, size12, ImVec2(pos.x, pos.y + S(1.0f)), Col::Accent, text.c_str(), S(1.5f));
            break;
        case THEME_GLASS:
            draw->AddText(FontSemibold, size12, ImVec2(pos.x, pos.y + S(1.0f)), WithAlpha(Col::Text, 0.88f), text.c_str());
            break;
        default:
            draw->AddRectFilled(ImVec2(pos.x, pos.y + S(2.0f)), ImVec2(pos.x + S(3.0f), pos.y + size12 + S(2.0f)), Col::Accent, S(2.0f));
            draw->AddText(FontSemibold, size12, ImVec2(pos.x + S(10.0f), pos.y + S(1.0f)), Col::TextDim, text.c_str());
            break;
        }

        ImGui::Dummy(ImVec2(1.0f, size12 + S(8.0f)));
    }

    return open;
}

void UI::EndPanel()
{
    ImGui::EndChild();

    // drawn into the parent: the child window renders on top of it
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    switch (Theme)
    {
    case THEME_XP:   // a group box
        draw->AddRectFilled(min, max, Col::Panel, S(4.0f));
        draw->AddRect(min, max, Mix(Col::Border, Col::Panel, 0.35f), S(4.0f));
        break;
    case THEME_CLASSIC:
        draw->AddRectFilled(min, max, Col::Panel);
        Bevel(draw, min, max, false);
        break;
    case THEME_GLASS:
    {
        const float r = Round(12.0f);
        draw->AddRectFilled(min, max, Col::Panel, r);
        draw->AddRect(min, max, Col::Border, r);
        draw->AddLine(ImVec2(min.x + r, min.y + 1.0f), ImVec2(max.x - r, min.y + 1.0f), Col::Light);   // the glass's lit top edge
        break;
    }
    default:
    {
        const float rounding = Aurora ? S(8.0f) : S(12.0f);
        draw->AddRectFilled(min, max, Col::Panel, rounding);
        draw->AddRect(min, max, Col::Border, rounding);
        break;
    }
    }
}

void UI::SectionTitle(const char* text)
{
    Gap(4.0f);
    const std::string label = Visible(text);
    const float size = ImGui::GetFontSize() * 0.78f;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImDrawList* draw = ImGui::GetWindowDrawList();

    const ImVec2 textSize = TextSize(FontSemibold, size, label.c_str());
    // Aurora / CS 1.6: in the accent; XP: its blue
    const ImU32 color = Theme == THEME_AURORA || Theme == THEME_CLASSIC ? Col::Accent :
        Theme == THEME_XP ? Mix(Col::Accent, IM_COL32(0, 0, 0, 255), 0.15f) : Col::TextDim;
    draw->AddText(FontSemibold, size, pos, color, label.c_str());
    const float lineY = std::floor(pos.y + textSize.y * 0.55f);

    if (Theme == THEME_CLASSIC)   // an etched line: dark over lit
    {
        draw->AddLine(ImVec2(pos.x + textSize.x + S(10.0f), lineY), ImVec2(pos.x + width, lineY), Col::Shadow);
        draw->AddLine(ImVec2(pos.x + textSize.x + S(10.0f), lineY + 1.0f), ImVec2(pos.x + width, lineY + 1.0f), Col::Light);
    }
    else
    {
        draw->AddLine(ImVec2(pos.x + textSize.x + S(10.0f), lineY), ImVec2(pos.x + width, lineY), Aurora ? WithAlpha(Col::Border, 0.6f) : Col::Border);
    }
    ImGui::Dummy(ImVec2(width, textSize.y + S(4.0f)));
}

void UI::Hint(const char* text)
{
    if (ShowTips)
        Note(text);
}

void UI::Note(const char* text)
{
    const std::string label = Visible(text);
    ImGui::PushStyleColor(ImGuiCol_Text, Col::TextDim);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(label.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

void UI::Gap(float pixels)
{
    ImGui::Dummy(ImVec2(1.0f, S(pixels)));
}

// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
// controls
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

bool UI::Button(const char* label, const ImVec2& size, Kind kind, bool enabled)
{
    const std::string text = Visible(label);
    ImFont* font = kind == Kind::Primary ? FontSemibold : FontText;
    const float fontSize = ImGui::GetFontSize();
    const ImVec2 textSize = TextSize(font, fontSize, text.c_str());

    ImVec2 box = size;
    if (box.x == 0.0f)
        box.x = textSize.x + S(30.0f);
    else if (box.x < 0.0f)
        box.x = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    if (box.y == 0.0f)
        box.y = S(36.0f);

    ImGui::BeginDisabled(!enabled);
    const bool clicked = ImGui::InvisibleButton(label, box);
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    ImGui::EndDisabled();

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float hover = Animate(ImGui::GetItemID(), hovered && enabled ? 1.0f : 0.0f);
    const float rounding = S(8.0f);
    const float alpha = enabled ? 1.0f : 0.4f;

    // XP / CS 1.6 / glass: their own button faces (ButtonFace)
    if (Theme >= THEME_XP)
    {
        const ImVec2 offset(0.0f, held && Theme != THEME_CLASSIC ? S(1.0f) : 0.0f);
        ButtonFace(draw, Add(min, offset), Add(max, offset), static_cast<int>(kind), hover, held, alpha);

        ImU32 color = Col::Text;

        if (kind == Kind::Primary)
            color = Theme == THEME_XP ? IM_COL32(255, 255, 255, 255) : Theme == THEME_CLASSIC ? Mix(Col::Accent, Col::AccentHot, hover) : Col::OnAccent;
        else if (kind == Kind::Danger)
            color = Theme == THEME_XP ? Mix(Col::Danger, IM_COL32(0, 0, 0, 255), 0.25f) : Col::Danger;
        else if (kind == Kind::Ghost)
            color = Mix(Col::TextDim, Col::Text, hover);

        // CS 1.6: a pressed button's text moves down and right (its face doesn't)
        const ImVec2 press = Theme == THEME_CLASSIC && held ? ImVec2(1.0f, 1.0f) : offset;
        const ImVec2 textPos(std::floor(min.x + (box.x - textSize.x) * 0.5f) + press.x, std::floor(min.y + (box.y - textSize.y) * 0.5f) + press.y);

        if (Theme == THEME_XP && kind == Kind::Primary)   // XP's shadowed white caption
            draw->AddText(font, fontSize, ImVec2(textPos.x + 1.0f, textPos.y + 1.0f), WithAlpha(IM_COL32(28, 79, 18, 255), alpha), text.c_str());

        draw->AddText(font, fontSize, textPos, WithAlpha(color, alpha), text.c_str());
        return clicked && enabled;
    }

    ImU32 fill = 0, border = 0, textColor = Col::Text;

    switch (kind)
    {
    case Kind::Primary:
        fill = Mix(Col::Accent, Col::AccentHot, hover);
        textColor = Col::OnAccent;
        break;
    case Kind::Secondary:
        fill = Mix(Col::Raised, Col::Hover, hover);
        border = Col::Border;
        break;
    case Kind::Danger:
        fill = WithAlpha(Col::Danger, 0.12f + 0.16f * hover);
        border = WithAlpha(Col::Danger, 0.8f);
        textColor = Mix(Col::Danger, Col::Text, hover * 0.5f);
        break;
    case Kind::Ghost:
        fill = WithAlpha(Col::Hover, hover);
        textColor = Mix(Col::TextDim, Col::Text, hover);
        break;
    }

    const ImVec2 offset(0.0f, held ? S(1.0f) : 0.0f);
    if (fill)
        draw->AddRectFilled(Add(min, offset), Add(max, offset), WithAlpha(fill, alpha), rounding);
    if (border)
        draw->AddRect(Add(min, offset), Add(max, offset), WithAlpha(border, alpha), rounding);

    const ImVec2 textPos(std::floor(min.x + (box.x - textSize.x) * 0.5f), std::floor(min.y + (box.y - textSize.y) * 0.5f));
    draw->AddText(font, fontSize, Add(textPos, offset), WithAlpha(textColor, alpha), text.c_str());

    return clicked && enabled;
}

bool UI::IconButton(const char* id, ImWchar icon, float size, const char* tooltip)
{
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
    const bool hovered = ImGui::IsItemHovered();
    const float hover = Animate(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    if (Theme == THEME_CLASSIC)
    {
        if (hover > 0.01f)
        {
            draw->AddRectFilled(min, max, WithAlpha(Col::Raised, hover));
            Bevel(draw, min, max, !ImGui::IsItemActive());
        }
    }
    else
    {
        draw->AddRectFilled(min, max, WithAlpha(Col::Hover, hover), Round(8.0f));
    }

    DrawCenteredIcon(draw, FontText, ImGui::GetFontSize() * 1.15f, { icon }, min, max, Mix(Col::TextDim, Col::Text, hover));

    if (hovered && tooltip)
        ImGui::SetTooltip("%s", Visible(tooltip).c_str());

    return clicked;
}

bool UI::Toggle(const char* label, bool* value, bool enabled)
{
    const std::string text = Visible(label);
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float height = S(30.0f);

    ImGui::BeginDisabled(!enabled);
    const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::EndDisabled();

    if (clicked && enabled)
        *value = !*value;

    const ImVec2 min = ImGui::GetItemRectMin();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float on = Animate(ImGui::GetItemID(), *value ? 1.0f : 0.0f);
    const float alpha = enabled ? 1.0f : 0.4f;

    if (Theme == THEME_XP || Theme == THEME_CLASSIC)
    {
        const float side = S(15.0f);
        const ImVec2 boxMin(std::floor(min.x + S(2.0f)), std::floor(min.y + (height - side) * 0.5f));
        CheckBox(draw, boxMin, side, on, hovered, alpha);
        draw->AddText(ImVec2(boxMin.x + side + S(9.0f), min.y + (height - ImGui::GetFontSize()) * 0.5f),
            WithAlpha(hovered ? Col::Text : Mix(Col::TextDim, Col::Text, 0.8f), alpha), text.c_str());
        return clicked && enabled;
    }

    const float textY = min.y + (height - ImGui::GetFontSize()) * 0.5f;
    draw->AddText(ImVec2(min.x, textY), WithAlpha(hovered ? Col::Text : Mix(Col::TextDim, Col::Text, 0.75f), alpha), text.c_str());

    const float trackW = S(40.0f), trackH = S(22.0f);
    const ImVec2 trackMin(min.x + width - trackW, min.y + (height - trackH) * 0.5f);
    const ImVec2 trackMax(trackMin.x + trackW, trackMin.y + trackH);
    draw->AddRectFilled(trackMin, trackMax, WithAlpha(Mix(Col::Border, Col::Accent, on), alpha), trackH * 0.5f);

    const float knobR = trackH * 0.5f - S(3.0f);
    const float knobX = Lerp(trackMin.x + trackH * 0.5f, trackMax.x - trackH * 0.5f, on);
    draw->AddCircleFilled(ImVec2(knobX, trackMin.y + trackH * 0.5f), knobR, WithAlpha(Mix(Col::Text, Col::OnAccent, on * 0.15f), alpha));

    return clicked && enabled;
}

bool UI::ToggleKey(const char* label, bool* value, const char* keyText, bool keyActive, bool* keyClicked)
{
    ImGui::PushID(label);
    const std::string text = Visible(label);
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float height = S(30.0f);
    const float trackW = S(40.0f), trackH = S(22.0f);
    const ImVec2 pos = ImGui::GetCursorScreenPos();

    // the key button: left of the switch, as wide as its text
    ImGui::PushFont(FontSemibold, 0.0f);
    const float keySize = ImGui::GetFontSize() * 0.85f;
    const ImVec2 keyTextSize = TextSize(FontSemibold, keySize, keyText ? keyText : "");
    ImGui::PopFont();
    const float keyW = std::max(S(46.0f), keyTextSize.x + S(20.0f));
    const float keyH = S(24.0f);
    const float keyX = pos.x + width - trackW - S(10.0f) - keyW;

    // the label part and the switch toggle; the key part is its own button
    ImGui::SetCursorScreenPos(pos);
    const bool clickedLabel = ImGui::InvisibleButton("##toggle_label", ImVec2(std::max(1.0f, keyX - S(6.0f) - pos.x), height));
    const bool hoveredLabel = ImGui::IsItemHovered();

    ImGui::SetCursorScreenPos(ImVec2(pos.x + width - trackW - S(4.0f), pos.y));
    const bool clickedSwitch = ImGui::InvisibleButton("##toggle_switch", ImVec2(trackW + S(4.0f), height));
    const bool hoveredSwitch = ImGui::IsItemHovered();
    const ImGuiID switchId = ImGui::GetItemID();

    ImGui::SetCursorScreenPos(ImVec2(keyX, pos.y + (height - keyH) * 0.5f));
    const bool clickedKey = ImGui::InvisibleButton("##toggle_key", ImVec2(keyW, keyH));
    const bool hoveredKey = ImGui::IsItemHovered();

    if (keyClicked)
        *keyClicked = clickedKey;

    const bool clicked = clickedLabel || clickedSwitch;
    if (clicked)
        *value = !*value;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float on = Animate(switchId, *value ? 1.0f : 0.0f);
    const bool hovered = hoveredLabel || hoveredSwitch;

    draw->AddText(ImVec2(pos.x, pos.y + (height - ImGui::GetFontSize()) * 0.5f), hovered ? Col::Text : Mix(Col::TextDim, Col::Text, 0.75f), text.c_str());

    // the key: a small chip (gold while it waits for a key)
    const ImVec2 keyMin(keyX, pos.y + (height - keyH) * 0.5f);
    const ImVec2 keyMax(keyMin.x + keyW, keyMin.y + keyH);
    if (Theme == THEME_CLASSIC)
    {
        draw->AddRectFilled(keyMin, keyMax, keyActive ? Col::Accent : (hoveredKey ? Col::Hover : Col::Raised));
        Bevel(draw, keyMin, keyMax, !keyActive);
    }
    else if (Theme == THEME_XP && !keyActive)
    {
        ButtonFace(draw, keyMin, keyMax, static_cast<int>(Kind::Secondary), hoveredKey ? 1.0f : 0.0f, false, 1.0f);
    }
    else
    {
        draw->AddRectFilled(keyMin, keyMax, keyActive ? Col::Accent : (hoveredKey ? Col::Hover : Col::Raised), Round(6.0f));
    }
    draw->AddText(FontSemibold, keySize, ImVec2(keyMin.x + (keyW - keyTextSize.x) * 0.5f, keyMin.y + (keyH - keyTextSize.y) * 0.5f),
        keyActive ? Col::OnAccent : Col::TextDim, keyText ? keyText : "");

    const ImVec2 trackMin(pos.x + width - trackW, pos.y + (height - trackH) * 0.5f);
    const ImVec2 trackMax(trackMin.x + trackW, trackMin.y + trackH);

    if (Theme == THEME_XP || Theme == THEME_CLASSIC)
    {
        const float side = S(15.0f);
        CheckBox(draw, ImVec2(std::floor(trackMax.x - side), std::floor(pos.y + (height - side) * 0.5f)), side, on, hoveredSwitch, 1.0f);
    }
    else
    {
        draw->AddRectFilled(trackMin, trackMax, Mix(Col::Border, Col::Accent, on), trackH * 0.5f);

        const float knobR = trackH * 0.5f - S(3.0f);
        const float knobX = Lerp(trackMin.x + trackH * 0.5f, trackMax.x - trackH * 0.5f, on);
        draw->AddCircleFilled(ImVec2(knobX, trackMin.y + trackH * 0.5f), knobR, Mix(Col::Text, Col::OnAccent, on * 0.15f));
    }

    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + height + ImGui::GetStyle().ItemSpacing.y));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    ImGui::PopID();
    return clicked;
}

bool UI::Segmented(const char* id, std::span<const char* const> options, int* selected)
{
    if (options.empty())
        return false;

    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float height = S(34.0f);
    const int count = static_cast<int>(options.size());
    *selected = std::clamp(*selected, 0, count - 1);

    ImGui::InvisibleButton(id, ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 min = ImGui::GetItemRectMin();
    const float segment = width / count;
    const int hoveredIndex = hovered ? std::clamp(static_cast<int>((ImGui::GetIO().MousePos.x - min.x) / segment), 0, count - 1) : -1;
    bool changed = false;

    if (ImGui::IsItemClicked() && hoveredIndex >= 0 && hoveredIndex != *selected)
    {
        *selected = hoveredIndex;
        changed = true;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 max(min.x + width, min.y + height);

    // XP / CS 1.6: a row of buttons, the picked one pressed in
    if (Theme == THEME_XP || Theme == THEME_CLASSIC)
    {
        for (int i = 0; i < count; ++i)
        {
            const bool picked = i == *selected;
            const ImVec2 segMin(std::floor(min.x + i * segment), min.y);
            const ImVec2 segMax(std::floor(min.x + (i + 1) * segment) - (i < count - 1 ? S(3.0f) : 0.0f), max.y);

            if (Theme == THEME_XP)
            {
                ButtonFace(draw, segMin, segMax, static_cast<int>(Kind::Secondary), i == hoveredIndex && !picked ? 1.0f : 0.0f, picked, 1.0f);
            }
            else
            {
                draw->AddRectFilled(segMin, segMax, picked ? Col::Panel : (i == hoveredIndex ? Col::Raised : Col::Background));
                Bevel(draw, segMin, segMax, !picked);
            }

            const std::string text = Visible(options[i]);
            const float fontSize = ImGui::GetFontSize() * 0.94f;
            ImFont* font = picked ? FontSemibold : FontText;
            const std::string fitted = Fit(text.c_str(), font, fontSize, segMax.x - segMin.x - S(10.0f));
            const ImVec2 textSize = TextSize(font, fontSize, fitted.c_str());
            const float press = picked ? 1.0f : 0.0f;
            const ImVec2 pos(std::floor((segMin.x + segMax.x - textSize.x) * 0.5f) + press, std::floor(min.y + (height - textSize.y) * 0.5f) + press);
            const ImU32 color = Theme == THEME_CLASSIC && picked ? Col::Accent : (picked || i == hoveredIndex ? Col::Text : Col::TextDim);
            draw->AddText(font, fontSize, pos, color, fitted.c_str());
        }

        return changed;
    }

    draw->AddRectFilled(min, max, Col::Raised, height * 0.5f);

    if (Theme == THEME_GLASS)
        draw->AddRect(min, max, Col::Border, height * 0.5f);

    // the gold pill slides to the selected segment
    const float pillX = Animate(ImGui::GetID(id), static_cast<float>(*selected), 16.0f);
    const ImVec2 pillMin(min.x + pillX * segment + S(3.0f), min.y + S(3.0f));
    const ImVec2 pillMax(pillMin.x + segment - S(6.0f), max.y - S(3.0f));
    draw->AddRectFilled(pillMin, pillMax, Col::Accent, (height - S(6.0f)) * 0.5f);

    for (int i = 0; i < count; ++i)
    {
        const std::string text = Visible(options[i]);
        const float fontSize = ImGui::GetFontSize() * 0.94f;
        const std::string fitted = Fit(text.c_str(), FontSemibold, fontSize, segment - S(12.0f));
        const ImVec2 textSize = TextSize(FontSemibold, fontSize, fitted.c_str());
        const ImVec2 pos(std::floor(min.x + i * segment + (segment - textSize.x) * 0.5f), std::floor(min.y + (height - textSize.y) * 0.5f));
        const ImU32 color = i == *selected ? Col::OnAccent : (i == hoveredIndex ? Col::Text : Col::TextDim);
        draw->AddText(FontSemibold, fontSize, pos, color, fitted.c_str());
    }

    return changed;
}

bool UI::Slider(const char* id, const char* label, float* value, float minValue, float maxValue, const char* valueText)
{
    const std::string text = Visible(label);
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    // label ................ value
    const ImVec2 row = ImGui::GetCursorScreenPos();
    draw->AddText(row, Mix(Col::TextDim, Col::Text, 0.75f), text.c_str());
    if (valueText)
    {
        const ImVec2 valueSize = TextSize(FontSemibold, ImGui::GetFontSize(), valueText);
        draw->AddText(FontSemibold, ImGui::GetFontSize(), ImVec2(row.x + width - valueSize.x, row.y), Col::Text, valueText);
    }
    ImGui::Dummy(ImVec2(width, ImGui::GetFontSize() + S(2.0f)));

    const float height = S(20.0f);
    ImGui::InvisibleButton(id, ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    const ImVec2 min = ImGui::GetItemRectMin();
    bool changed = false;

    if (active && maxValue > minValue)
    {
        const float t = std::clamp((ImGui::GetIO().MousePos.x - min.x) / width, 0.0f, 1.0f);
        const float next = minValue + t * (maxValue - minValue);

        if (next != *value)
        {
            *value = next;
            changed = true;
        }
    }

    const float t = maxValue > minValue ? std::clamp((*value - minValue) / (maxValue - minValue), 0.0f, 1.0f) : 0.0f;
    const float trackY = min.y + height * 0.5f;
    const float trackH = S(4.0f);

    if (Theme == THEME_XP || Theme == THEME_CLASSIC)
    {
        const float x = std::floor(min.x + S(6.0f) + (width - S(12.0f)) * t);
        const ImVec2 thumbMin(x - S(5.0f), std::floor(trackY - S(9.0f)));
        const ImVec2 thumbMax(x + S(6.0f), std::floor(trackY + S(9.0f)));
        const float y = std::floor(trackY);

        if (Theme == THEME_XP)
        {
            // a sunken channel, the filled part in the accent, the thumb a little raised button
            draw->AddRectFilled(ImVec2(min.x, y - S(2.0f)), ImVec2(min.x + width, y + S(2.0f)), Col::Raised);
            draw->AddRect(ImVec2(min.x, y - S(2.0f)), ImVec2(min.x + width, y + S(2.0f)), Col::Border);
            draw->AddRectFilled(ImVec2(min.x + 1.0f, y - S(1.0f)), ImVec2(x, y + S(1.0f)), WithAlpha(Col::Accent, 0.55f));
            ButtonFace(draw, thumbMin, thumbMax, static_cast<int>(Kind::Secondary), hovered || active ? 1.0f : 0.0f, active, 1.0f);
        }
        else
        {
            // an etched groove, the filled part in the accent, a bevelled thumb
            draw->AddLine(ImVec2(min.x, y - 1.0f), ImVec2(min.x + width, y - 1.0f), Col::Shadow);
            draw->AddLine(ImVec2(min.x, y), ImVec2(min.x + width, y), Col::Light);
            draw->AddLine(ImVec2(min.x, y - 1.0f), ImVec2(x, y - 1.0f), Col::Accent, 2.0f);
            draw->AddRectFilled(thumbMin, thumbMax, hovered || active ? Col::Raised : Col::Background);
            Bevel(draw, thumbMin, thumbMax, !active);
        }

        return changed;
    }

    draw->AddRectFilled(ImVec2(min.x, trackY - trackH * 0.5f), ImVec2(min.x + width, trackY + trackH * 0.5f), Col::Border, trackH);
    draw->AddRectFilled(ImVec2(min.x, trackY - trackH * 0.5f), ImVec2(min.x + width * t, trackY + trackH * 0.5f), Col::Accent, trackH);

    const float grow = Animate(ImGui::GetItemID(), (hovered || active) ? 1.0f : 0.0f);
    const float knob = S(7.0f) + S(2.0f) * grow;
    draw->AddCircleFilled(ImVec2(min.x + width * t, trackY), knob + S(3.0f), WithAlpha(Col::Accent, 0.18f * grow));
    draw->AddCircleFilled(ImVec2(min.x + width * t, trackY), knob, Col::Text);
    draw->AddCircle(ImVec2(min.x + width * t, trackY), knob, Col::Accent, 0, S(2.0f));

    return changed;
}

namespace
{
    // How much one repeat of a held +/- adds: faster the longer it's held (1, 5, 25, 100).
    int HoldStep()
    {
        const float held = ImGui::GetIO().MouseDownDuration[ImGuiMouseButton_Left];
        return held < 1.2f ? 1 : held < 2.4f ? 5 : held < 3.6f ? 25 : 100;
    }
}

bool UI::Stepper(const char* id, const char* label, int* value, int minValue, int maxValue)
{
    ImGui::PushID(id);
    const std::string text = Visible(label);
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float height = S(34.0f);
    const float box = S(150.0f);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    bool changed = false;

    draw->AddText(ImVec2(pos.x, pos.y + (height - ImGui::GetFontSize()) * 0.5f), Mix(Col::TextDim, Col::Text, 0.75f), text.c_str());

    const ImVec2 boxMin(pos.x + width - box, pos.y);
    const ImVec2 boxMax(boxMin.x + box, pos.y + height);
    FieldBox(draw, boxMin, boxMax, 8.0f);

    // - and +: once on press, then again and again while held
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);

    ImGui::SetCursorScreenPos(boxMin);
    if (IconButton("##minus", 0xE15B, height))   // remove (Material Symbols)
    {
        *value = std::max(minValue, *value - HoldStep());
        changed = true;
    }

    ImGui::SetCursorScreenPos(ImVec2(boxMax.x - height, boxMin.y));
    if (IconButton("##plus", 0xE145, height))   // add
    {
        *value = std::min(maxValue, *value + HoldStep());
        changed = true;
    }

    ImGui::PopItemFlag();

    // the number in the middle: click it and type
    const float fieldWidth = box - height * 2.0f;
    char number[16];
    snprintf(number, sizeof(number), "%d", *value);

    ImGui::PushFont(FontSemibold, 0.0f);
    const float frameHeight = ImGui::GetFrameHeight();
    const float textWidth = ImGui::CalcTextSize(number).x;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::max(0.0f, std::floor((fieldWidth - textWidth) * 0.5f)), ImGui::GetStyle().FramePadding.y));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, 0);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, WithAlpha(Col::Hover, 0.6f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, WithAlpha(Col::Hover, 0.6f));

    ImGui::SetCursorScreenPos(ImVec2(boxMin.x + height, boxMin.y + (height - frameHeight) * 0.5f));
    ImGui::SetNextItemWidth(fieldWidth);
    int typed = *value;

    if (ImGui::InputScalar("##value", ImGuiDataType_S32, &typed, nullptr, nullptr, "%d",
        ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_AutoSelectAll))
    {
        typed = std::clamp(typed, minValue, maxValue);

        if (typed != *value)
        {
            *value = typed;
            changed = true;
        }
    }

    const bool typing = ImGui::IsItemActive();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar();
    ImGui::PopFont();

    if (typing)
        draw->AddRect(boxMin, boxMax, WithAlpha(Col::Accent, 0.7f), S(8.0f));

    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + height + ImGui::GetStyle().ItemSpacing.y));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    ImGui::PopID();
    return changed;
}

bool UI::FloatField(const char* id, const char* label, float* value, float minValue, float maxValue, float step, const char* format)
{
    ImGui::PushID(id);
    const std::string text = Visible(label);
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float height = S(34.0f);
    const float box = S(190.0f);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    bool changed = false;

    draw->AddText(ImVec2(pos.x, pos.y + (height - ImGui::GetFontSize()) * 0.5f), Mix(Col::TextDim, Col::Text, 0.75f), text.c_str());

    const ImVec2 boxMin(pos.x + width - box, pos.y);
    const ImVec2 boxMax(boxMin.x + box, pos.y + height);
    FieldBox(draw, boxMin, boxMax, 8.0f);

    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);

    ImGui::SetCursorScreenPos(boxMin);
    if (IconButton("##minus", 0xE15B, height))
    {
        *value = std::max(minValue, *value - step * static_cast<float>(HoldStep()));
        changed = true;
    }

    ImGui::SetCursorScreenPos(ImVec2(boxMax.x - height, boxMin.y));
    if (IconButton("##plus", 0xE145, height))
    {
        *value = std::min(maxValue, *value + step * static_cast<float>(HoldStep()));
        changed = true;
    }

    ImGui::PopItemFlag();

    // the number in the middle: click it and type (any precision)
    const float fieldWidth = box - height * 2.0f;
    char number[32];
    snprintf(number, sizeof(number), format, *value);

    ImGui::PushFont(FontSemibold, 0.0f);
    const float frameHeight = ImGui::GetFrameHeight();
    const float textWidth = ImGui::CalcTextSize(number).x;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::max(0.0f, std::floor((fieldWidth - textWidth) * 0.5f)), ImGui::GetStyle().FramePadding.y));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, 0);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, WithAlpha(Col::Hover, 0.6f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, WithAlpha(Col::Hover, 0.6f));

    ImGui::SetCursorScreenPos(ImVec2(boxMin.x + height, boxMin.y + (height - frameHeight) * 0.5f));
    ImGui::SetNextItemWidth(fieldWidth);
    float typed = *value;

    if (ImGui::InputFloat("##value", &typed, 0.0f, 0.0f, format, ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_AutoSelectAll))
    {
        typed = std::clamp(typed, minValue, maxValue);

        if (typed != *value)
        {
            *value = typed;
            changed = true;
        }
    }

    const bool typing = ImGui::IsItemActive();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar();
    ImGui::PopFont();

    if (typing)
        draw->AddRect(boxMin, boxMax, WithAlpha(Col::Accent, 0.7f), S(8.0f));

    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + height + ImGui::GetStyle().ItemSpacing.y));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    ImGui::PopID();
    return changed;
}

bool UI::Search(const char* id, const char* hint, std::string* text)
{
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float height = S(36.0f);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    FieldBox(draw, pos, ImVec2(pos.x + width, pos.y + height), 9.0f);
    DrawCenteredIcon(draw, FontText, ImGui::GetFontSize() * 1.1f, { 0xE8B6 }, pos, ImVec2(pos.x + height, pos.y + height), Col::TextDim);   // search

    const float frameHeight = ImGui::GetFrameHeight();
    ImGui::SetCursorScreenPos(ImVec2(pos.x + height - S(6.0f), pos.y + (height - frameHeight) * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, 0);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, 0);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, 0);
    const bool hasText = !text->empty();
    ImGui::SetNextItemWidth(width - height - (hasText ? height - S(6.0f) : 0.0f));
    const std::string hintText = Visible(hint);
    bool changed = ImGui::InputTextWithHint(id, hintText.c_str(), text);
    const bool focused = ImGui::IsItemActive();
    ImGui::PopStyleColor(3);

    if (focused)
        draw->AddRect(pos, ImVec2(pos.x + width, pos.y + height), WithAlpha(Col::Accent, 0.7f), Round(9.0f));

    // something typed: an x at the end clears it
    if (hasText)
    {
        const ImVec2 clearMin(pos.x + width - height, pos.y);
        ImGui::SetCursorScreenPos(clearMin);
        ImGui::PushID(id);
        const bool clear = ImGui::InvisibleButton("##clear", ImVec2(height, height));
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        DrawCenteredIcon(draw, FontText, ImGui::GetFontSize(), { 0xE5CD }, clearMin, ImVec2(clearMin.x + height, clearMin.y + height),
            hovered ? Col::Text : Col::TextDim);   // close

        if (clear)
        {
            text->clear();
            changed = true;
        }
    }

    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + height + ImGui::GetStyle().ItemSpacing.y));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    return changed;
}

void UI::Status(bool ok, const char* text, const char* tooltip)
{
    const std::string label = Visible(text);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float lineHeight = ImGui::GetTextLineHeight();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 color = ok ? Col::Success : Col::Warning;
    const ImVec2 dot(pos.x + S(5.0f), pos.y + lineHeight * 0.5f);

    if (!ok)   // a slow pulse while waiting
    {
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 3.0f);
        draw->AddCircleFilled(dot, S(4.0f) + S(3.0f) * pulse, WithAlpha(color, 0.25f * (1.0f - pulse)));
    }

    draw->AddCircleFilled(dot, S(4.0f), color);
    draw->AddText(ImVec2(pos.x + S(16.0f), pos.y), Col::TextDim, label.c_str());
    ImGui::Dummy(ImVec2(S(16.0f) + ImGui::CalcTextSize(label.c_str()).x, lineHeight));

    if (tooltip && *tooltip && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tooltip);
}

void UI::Chip(const char* text, ImU32 color)
{
    const std::string label = Visible(text);
    const float fontSize = ImGui::GetFontSize() * 0.86f;
    const ImVec2 textSize = TextSize(FontSemibold, fontSize, label.c_str());
    const ImVec2 size(textSize.x + S(18.0f), textSize.y + S(8.0f));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    draw->AddRectFilled(pos, Add(pos, size), WithAlpha(color, Theme == THEME_XP ? 0.2f : 0.14f),
        Theme == THEME_CLASSIC ? 0.0f : Theme == THEME_XP ? S(2.0f) : size.y * 0.5f);
    draw->AddText(FontSemibold, fontSize, ImVec2(pos.x + S(9.0f), pos.y + S(4.0f)), color, label.c_str());
    ImGui::Dummy(size);
}

// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
// cards
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

UI::Grid UI::MakeGrid(float minWidth)
{
    minWidth *= CardPictureScale;   // the tab's picture size
    const float available = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    Grid grid;
    grid.columns = std::max(1, static_cast<int>((available + gap) / (minWidth + gap)));
    grid.width = std::floor((available - gap * (grid.columns - 1)) / grid.columns);
    return grid;
}

float UI::CardHeight(float width)
{
    const float pad = S(8.0f);
    return std::floor(width * 0.64f) + pad + ImGui::GetFontSize() * (0.95f + 0.82f) * CardTextScale + S(3.0f) + pad;
}

UI::Grid UI::MakeGridFitting(int count, float minWidth, float maxWidth)
{
    Grid best = MakeGrid(minWidth);   // (it scales minWidth itself)
    maxWidth *= CardPictureScale;
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float gapX = ImGui::GetStyle().ItemSpacing.x;
    const float gapY = ImGui::GetStyle().ItemSpacing.y;

    if (count <= 0 || available.y <= 0.0f)
        return best;

    // fewer columns = wider cards; as long as everything still fits below
    for (int columns = best.columns - 1; columns >= 1; --columns)
    {
        const float width = std::floor((std::max(1.0f, available.x) - gapX * static_cast<float>(columns - 1)) / static_cast<float>(columns));

        if (width > maxWidth)
            break;

        const int rows = (count + columns - 1) / columns;

        if (static_cast<float>(rows) * (CardHeight(width) + gapY) - gapY > available.y)
            break;

        best.columns = columns;
        best.width = width;
    }

    return best;
}

void UI::NextCell(Grid& grid)
{
    if (grid.index % grid.columns != 0)
        ImGui::SameLine();

    ++grid.index;
}

std::string UI::Fit(const char* text, ImFont* font, float size, float width)
{
    if (!text)
        return {};

    if (TextSize(font, size, text).x <= width)
        return text;

    std::string cut = text;

    while (!cut.empty())
    {
        // whole UTF-8 characters: pop until the byte taken off was the character's first (not a 10xxxxxx continuation)
        unsigned char removed = 0;
        do
        {
            removed = static_cast<unsigned char>(cut.back());
            cut.pop_back();
        } while (!cut.empty() && (removed & 0xC0) == 0x80);

        if (TextSize(font, size, (cut + "...").c_str()).x <= width)
            return cut + "...";
    }

    return "...";
}

void UI::DrawImage(ImDrawList* draw, const CardImage& image, const ImVec2& min, const ImVec2& max)
{
    if (!image.texture || image.width <= 0.0f || image.height <= 0.0f)
        return;

    const float areaW = max.x - min.x;
    const float areaH = max.y - min.y;
    const float scale = std::min(areaW / image.width, areaH / image.height);
    const ImVec2 size(image.width * scale, image.height * scale);
    const ImVec2 pos(min.x + (areaW - size.x) * 0.5f, min.y + (areaH - size.y) * 0.5f);
    draw->AddImage(image.texture, pos, Add(pos, size), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), image.tint);
}

void UI::RarityBackdrop(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImU32 rarity, ImU32 base, float strength, float rounding,
    ImDrawFlags corners)
{
    const float width = max.x - min.x;
    const float height = max.y - min.y;

    if (width < 1.0f || height < 1.0f)
        return;

    strength = std::clamp(strength, 0.0f, 1.0f);
    const ImU32 left = Mix(base, rarity, 0.80f * strength);
    const ImU32 right = Mix(base, rarity, 0.10f * strength);

    // one rounded fill, coloured per vertex (keeps each vertex's alpha: the anti-aliased edge)
    const int first = draw->VtxBuffer.Size;
    draw->AddRectFilled(min, max, IM_COL32_WHITE, rounding, corners);

    for (int i = first; i < draw->VtxBuffer.Size; ++i)
    {
        ImDrawVert& vertex = draw->VtxBuffer[i];
        const float x = std::clamp((vertex.pos.x - min.x) / width, 0.0f, 1.0f);
        const float y = std::clamp((vertex.pos.y - min.y) / height, 0.0f, 1.0f);
        const float light = 0.10f * strength * std::max(0.0f, 1.0f - 0.6f * x - 0.8f * y);
        const ImU32 color = Mix(Mix(left, right, x), IM_COL32_WHITE, light);
        vertex.col = (color & ~IM_COL32_A_MASK) | (vertex.col & IM_COL32_A_MASK);
    }

    // the mesh: thin dark diagonals both ways, clipped to the backdrop
    const float step = std::max(4.0f, S(5.0f));
    const ImU32 line = IM_COL32(0, 0, 0, static_cast<int>(26.0f * strength));
    draw->PushClipRect(min, max, true);

    for (float offset = -height; offset < width; offset += step)
    {
        draw->AddLine(ImVec2(min.x + offset, max.y), ImVec2(min.x + offset + height, min.y), line);
        draw->AddLine(ImVec2(min.x + offset, min.y), ImVec2(min.x + offset + height, max.y), line);
    }

    draw->PopClipRect();
}

bool UI::Card(const char* id, float width, const std::string& title, const std::string& subtitle, ImU32 rarity, bool selected,
    const std::function<CardImage()>& image, const char* badge, ImU32 badgeColor)
{
    const float pad = S(8.0f);
    const float imageHeight = std::floor(width * 0.64f);
    const float titleSize = ImGui::GetFontSize() * 0.95f * CardTextScale;   // the tab's text size
    const float subSize = ImGui::GetFontSize() * 0.82f * CardTextScale;
    const float height = imageHeight + pad + titleSize + S(3.0f) + subSize + pad;

    ImGui::PushID(id);
    const bool clicked = ImGui::InvisibleButton("##card", ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiID cardId = ImGui::GetItemID();
    const float hover = Animate(cardId, hovered ? 1.0f : 0.0f);
    ImGui::PopID();

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();

    if (!ImGui::IsRectVisible(min, max))
        return clicked;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float rounding = Round(10.0f);
    const bool flat = Theme == THEME_XP || Theme == THEME_CLASSIC;   // no lift on a pointed-at card
    const ImVec2 lift(0.0f, flat ? 0.0f : -S(2.0f) * hover);
    const ImVec2 a = Add(min, lift), b = Add(max, lift);

    ImU32 fill = Mix(Col::Raised, Col::Hover, hover * 0.8f);

    if (Theme == THEME_XP)
        fill = selected ? Mix(Col::Raised, Col::Accent, 0.12f) : Mix(Col::Raised, Col::Hover, hover * 0.5f);
    else if (Theme == THEME_CLASSIC)
        fill = selected ? Col::Raised : Mix(Col::Background, Col::Raised, hover * 0.6f);

    draw->AddRectFilled(a, b, fill, rounding);

    // picture well: the rarity's backdrop (CS2's loadout card look); no rarity: a faint glow from the bottom
    const ImVec2 wellMin(a.x + S(1.0f), a.y + S(1.0f));
    const ImVec2 wellMax(b.x - S(1.0f), a.y + imageHeight);

    if (rarity)
        RarityBackdrop(draw, wellMin, wellMax, rarity, fill, 0.8f + 0.2f * hover, std::max(0.0f, rounding - S(1.0f)), ImDrawFlags_RoundCornersTop);
    else
    {
        const ImU32 glow = WithAlpha(Col::Text, 0.03f);
        draw->AddRectFilledMultiColor(wellMin, wellMax, WithAlpha(glow, 0.0f), WithAlpha(glow, 0.0f), glow, glow);
    }

    DrawImage(draw, image(), ImVec2(wellMin.x + S(10.0f), wellMin.y + S(8.0f)), ImVec2(wellMax.x - S(10.0f), wellMax.y - S(6.0f)));

    if (rarity)
        draw->AddRectFilled(ImVec2(a.x + pad, wellMax.y - S(3.0f)), ImVec2(b.x - pad, wellMax.y), rarity, S(2.0f));

    if (badge && *badge)
    {
        const float badgeSize = ImGui::GetFontSize() * 0.72f;
        const ImVec2 badgeText = TextSize(FontSemibold, badgeSize, badge);
        const ImVec2 badgeMin(a.x + S(6.0f), a.y + S(6.0f));
        const ImVec2 badgeMax(badgeMin.x + badgeText.x + S(10.0f), badgeMin.y + badgeText.y + S(4.0f));
        draw->AddRectFilled(badgeMin, badgeMax, WithAlpha(badgeColor, 0.9f), (badgeMax.y - badgeMin.y) * 0.5f);
        draw->AddText(FontSemibold, badgeSize, ImVec2(badgeMin.x + S(5.0f), badgeMin.y + S(2.0f)), Col::OnAccent, badge);
    }

    const float textWidth = width - pad * 2.0f;
    const std::string line1 = Fit(title.c_str(), FontSemibold, titleSize, textWidth);
    const std::string line2 = Fit(subtitle.c_str(), FontText, subSize, textWidth);
    ImU32 titleColor = Col::Text;

    if (Theme == THEME_XP && selected)   // XP's selected item: its name on the highlight
    {
        const float w = TextSize(FontSemibold, titleSize, line1.c_str()).x;
        draw->AddRectFilled(ImVec2(a.x + pad - S(3.0f), wellMax.y + pad * 0.75f - S(1.0f)),
            ImVec2(a.x + pad + w + S(3.0f), wellMax.y + pad * 0.75f + titleSize + S(1.0f)), Col::Accent);
        titleColor = Col::OnAccent;
    }
    else if (Theme == THEME_CLASSIC && selected)
    {
        titleColor = Col::Accent;
    }

    draw->AddText(FontSemibold, titleSize, ImVec2(a.x + pad, wellMax.y + pad * 0.75f), titleColor, line1.c_str());
    draw->AddText(FontText, subSize, ImVec2(a.x + pad, wellMax.y + pad * 0.75f + titleSize + S(3.0f)), Col::TextDim, line2.c_str());

    switch (Theme)
    {
    case THEME_CLASSIC:
        Bevel(draw, a, b, !selected);
        if (selected)
            draw->AddRect(a, b, Col::Accent);
        break;
    case THEME_GLASS:
        if (selected)
        {
            draw->AddRect(ImVec2(a.x - S(3.0f), a.y - S(3.0f)), ImVec2(b.x + S(3.0f), b.y + S(3.0f)), WithAlpha(Col::Text, 0.15f), rounding + S(3.0f), 0, S(3.0f));
            draw->AddRect(a, b, WithAlpha(Col::Text, 0.95f), rounding, 0, S(1.5f));
        }
        else
        {
            draw->AddRect(a, b, Mix(Col::Border, WithAlpha(Col::Text, 0.5f), hover * 0.6f), rounding);
        }
        break;
    default:
        if (selected)
            draw->AddRect(a, b, Col::Accent, rounding, 0, S(2.0f));
        else
            draw->AddRect(a, b, Mix(Col::Border, WithAlpha(Col::Accent, 0.6f), hover * 0.6f), rounding);
        break;
    }

    Sheen(draw, a, b, cardId, hovered && AuroraCardSheen, rounding);

    if (hovered && TextSize(FontSemibold, titleSize, title.c_str()).x > textWidth)
        ImGui::SetTooltip("%s", title.c_str());

    return clicked;
}

namespace
{
    // A small slider on one line: "label ──●── 120%" (5 % steps). True = changed. (CardSizeRow)
    bool MiniSlider(const char* id, const char* label, float* value, float minValue, float maxValue, float trackWidth, float height)
    {
        const std::string text = Visible(label);
        const float fontSize = ImGui::GetFontSize() * 0.86f;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const ImVec2 labelSize = TextSize(UI::FontText, fontSize, text.c_str());
        draw->AddText(UI::FontText, fontSize, ImVec2(pos.x, pos.y + std::floor((height - labelSize.y) * 0.5f)), UI::Col::TextDim, text.c_str());

        ImGui::SetCursorScreenPos(ImVec2(pos.x + labelSize.x + S(8.0f), pos.y));
        ImGui::InvisibleButton(id, ImVec2(trackWidth, height));
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        const ImVec2 min = ImGui::GetItemRectMin();
        bool changed = false;

        if (active && maxValue > minValue)
        {
            const float t = std::clamp((ImGui::GetIO().MousePos.x - min.x) / trackWidth, 0.0f, 1.0f);
            const float next = std::clamp(std::round((minValue + t * (maxValue - minValue)) * 20.0f) / 20.0f, minValue, maxValue);

            if (next != *value)
            {
                *value = next;
                changed = true;
            }
        }

        const float t = maxValue > minValue ? std::clamp((*value - minValue) / (maxValue - minValue), 0.0f, 1.0f) : 0.0f;
        const float trackY = min.y + height * 0.5f;
        const float trackH = S(3.0f);
        draw->AddRectFilled(ImVec2(min.x, trackY - trackH * 0.5f), ImVec2(min.x + trackWidth, trackY + trackH * 0.5f), UI::Col::Border, trackH);
        draw->AddRectFilled(ImVec2(min.x, trackY - trackH * 0.5f), ImVec2(min.x + trackWidth * t, trackY + trackH * 0.5f), UI::Col::Accent, trackH);

        const float grow = Animate(ImGui::GetItemID(), (hovered || active) ? 1.0f : 0.0f);
        const float knob = S(5.5f) + S(1.5f) * grow;
        draw->AddCircleFilled(ImVec2(min.x + trackWidth * t, trackY), knob, UI::Col::Text);
        draw->AddCircle(ImVec2(min.x + trackWidth * t, trackY), knob, UI::Col::Accent, 0, S(1.5f));

        char number[16];
        snprintf(number, sizeof(number), "%d%%", static_cast<int>(std::lround(*value * 100.0f)));
        draw->AddText(UI::FontSemibold, fontSize, ImVec2(min.x + trackWidth + S(8.0f), pos.y + std::floor((height - fontSize) * 0.5f)), UI::Col::Text, number);

        ImGui::SetCursorScreenPos(pos);
        ImGui::Dummy(ImVec2(labelSize.x + S(8.0f) + trackWidth + S(8.0f) + TextSize(UI::FontSemibold, fontSize, "200%").x, height));
        return changed;
    }
}

bool UI::CardSizeRow(const char* id, float* picture, float* text)
{
    ImGui::PushID(id);
    const float height = S(24.0f);
    const float track = S(110.0f);
    const float fontSize = ImGui::GetFontSize() * 0.86f;
    const float number = TextSize(FontSemibold, fontSize, "200%").x;
    const auto width = [&](const char* label) { return TextSize(FontText, fontSize, Visible(label).c_str()).x + S(8.0f) + track + S(8.0f) + number; };
    const float total = width("Pictures") + S(18.0f) + width("Text size") + S(10.0f) + height;

    // at the right of the line
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - total));
    bool changed = MiniSlider("##card_picture", "Pictures", picture, 0.6f, 2.0f, track, height);
    ImGui::SameLine(0.0f, S(18.0f));
    changed |= MiniSlider("##card_text", "Text size", text, 0.6f, 2.0f, track, height);
    ImGui::SameLine(0.0f, S(10.0f));

    if (IconButton("##card_size_reset", 0xE5D5, height, "Back to the usual size") && (*picture != 1.0f || *text != 1.0f))
    {
        *picture = 1.0f;
        *text = 1.0f;
        changed = true;
    }

    ImGui::PopID();
    return changed;
}

// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
// top bar
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

std::uint64_t Brand::PieceUi()
{
    static const volatile std::uint64_t piece = 0x3D91C7E200E66802ull;   // volatile: read at run time, never folded into the name
    return piece;
}

void UI::Logo(ImDrawList* draw, const ImVec2& min, float size)
{
    const ImVec2 max(min.x + size, min.y + size);
    const float rounding = size * 0.26f;
    draw->AddRectFilled(min, max, Col::Accent, rounding);
    draw->AddRectFilled(min, ImVec2(max.x, min.y + size * 0.5f), WithAlpha(Col::AccentHot, 0.6f), rounding, ImDrawFlags_RoundCornersTop);

    // a case lid and a star
    const float lid = min.y + size * 0.36f;
    draw->AddLine(ImVec2(min.x + size * 0.18f, lid), ImVec2(max.x - size * 0.18f, lid), Col::OnAccent, std::max(1.0f, size * 0.07f));
    Star(draw, ImVec2(min.x + size * 0.5f, min.y + size * 0.64f), size * 0.22f, Col::OnAccent);
}

float UI::TopTabWidth(const char* label, bool iconOnly)
{
    const float fontSize = ImGui::GetFontSize();
    const float iconSize = fontSize * 1.2f;

    if (iconOnly)
        return iconSize + S(24.0f);

    return iconSize + S(8.0f) + TextSize(FontSemibold, fontSize, Visible(label).c_str()).x + S(24.0f);
}

bool UI::TopTab(const char* label, ImWchar icon, bool selected, float height, bool iconOnly)
{
    const std::string text = Visible(label);
    const float fontSize = ImGui::GetFontSize();
    const float iconSize = fontSize * 1.2f;
    const ImVec2 textSize = TextSize(FontSemibold, fontSize, text.c_str());
    const float width = TopTabWidth(label, iconOnly);

    const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    const float hover = Animate(ImGui::GetItemID(), hovered || selected ? 1.0f : 0.0f);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    ImU32 color = selected ? Col::Text : Mix(Col::TextDim, Col::Text, hover);
    ImU32 iconColor = selected ? Col::Accent : color;
    float lift = 0.0f;   // XP / CS 1.6: the other tabs sit a little lower

    switch (Theme)
    {
    case THEME_XP:
    {
        // a property sheet's tab: the picked one the sheet's white with an orange top edge, joined to the sheet
        const float r = S(3.0f);
        const ImVec2 tMin(min.x, min.y + (selected ? 0.0f : S(3.0f)));
        const ImVec2 tMax(max.x - S(2.0f), max.y + (selected ? 1.0f : 0.0f));

        if (selected)
            draw->AddRectFilled(tMin, tMax, Col::Panel, r, ImDrawFlags_RoundCornersTop);
        else
            Gradient(draw, tMin, tMax, Col::Raised, Mix(Col::Raised, Col::Background, 0.6f), r, ImDrawFlags_RoundCornersTop);

        draw->AddRect(tMin, ImVec2(tMax.x, tMax.y + (selected ? 2.0f : 0.0f)), Col::Border, r, ImDrawFlags_RoundCornersTop);

        if (selected || hover > 0.01f)
            draw->AddRectFilled(tMin, ImVec2(tMax.x, tMin.y + S(3.0f)), WithAlpha(IM_COL32(255, 200, 60, 255), selected ? 1.0f : hover), r,
                ImDrawFlags_RoundCornersTop);

        if (selected)   // the sheet's top line under it gone
            draw->AddLine(ImVec2(tMin.x + 1.0f, tMax.y), ImVec2(tMax.x - 1.0f, tMax.y), Col::Panel, 2.0f);

        color = Col::Text;
        lift = selected ? 0.0f : S(1.5f);
        break;
    }
    case THEME_CLASSIC:
    {
        // VGUI's tabs: raised, the picked one in the page's colour, joined to it
        const ImVec2 tMin(min.x, min.y + (selected ? 0.0f : S(3.0f)));
        const ImVec2 tMax(max.x - S(2.0f), max.y + (selected ? 1.0f : 0.0f));
        draw->AddRectFilled(tMin, tMax, selected ? Col::Background : Col::Panel);
        draw->AddLine(ImVec2(tMin.x, tMin.y), ImVec2(tMax.x - 1.0f, tMin.y), Col::Light);
        draw->AddLine(ImVec2(tMin.x, tMin.y), ImVec2(tMin.x, tMax.y), Col::Light);
        draw->AddLine(ImVec2(tMax.x - 1.0f, tMin.y), ImVec2(tMax.x - 1.0f, tMax.y), Col::Shadow);
        color = selected ? Col::Accent : Mix(Col::TextDim, Col::Text, hover);
        iconColor = color;
        lift = selected ? 0.0f : S(1.5f);
        break;
    }
    case THEME_GLASS:
    {
        // pills in the bar: the picked one solid
        const ImVec2 tMin(min.x + S(2.0f), min.y + S(5.0f));
        const ImVec2 tMax(max.x - S(2.0f), max.y - S(5.0f));
        const float r = (tMax.y - tMin.y) * 0.5f;

        if (selected)
            draw->AddRectFilled(tMin, tMax, Col::Accent, r);
        else if (hover > 0.01f)
            draw->AddRectFilled(tMin, tMax, WithAlpha(Col::Hover, hover), r);

        color = selected ? Col::OnAccent : Mix(Col::TextDim, Col::Text, hover);
        iconColor = color;
        break;
    }
    default:
        if (selected)
            draw->AddRectFilled(ImVec2(min.x + S(10.0f), max.y - S(3.0f)), ImVec2(max.x - S(10.0f), max.y), Col::Accent, S(2.0f));
        break;
    }

    const float x = iconOnly ? std::floor(min.x + (width - iconSize) * 0.5f) : min.x + S(12.0f);
    const float midY = min.y + height * 0.5f + lift;
    DrawCenteredIcon(draw, FontText, iconSize, { icon }, ImVec2(x, midY - iconSize * 0.5f), ImVec2(x + iconSize, midY + iconSize * 0.5f), iconColor);

    if (!iconOnly)
        draw->AddText(FontSemibold, fontSize, ImVec2(x + iconSize + S(8.0f), std::floor(midY - textSize.y * 0.5f)), color, text.c_str());
    else if (hovered)
        ImGui::SetTooltip("%s", text.c_str());

    Sheen(draw, min, max, ImGui::GetItemID(), hovered && AuroraTabSweep);
    return clicked;
}

// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
// pop-ups
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

ImVec2 UI::ToastSize(const char* text, float wrapWidth)
{
    const float fontSize = ImGui::GetFontSize();
    const ImVec2 textSize = FontSemibold->CalcTextSizeA(fontSize, FLT_MAX, wrapWidth, text);
    return ImVec2(textSize.x + S(34.0f), textSize.y + S(22.0f));
}

void UI::Toast(ImDrawList* draw, const ImVec2& min, const ImVec2& max, const char* text, float wrapWidth, ImU32 accent, float alpha)
{
    const ImU32 color = accent ? accent : Col::Accent;
    const float rounding = Round(10.0f);
    draw->AddRectFilled(Add(min, S(0.0f, 3.0f)), Add(max, S(0.0f, 3.0f)), WithAlpha(IM_COL32(0, 0, 0, 255), 0.35f * alpha), rounding);
    draw->AddRectFilled(min, max, WithAlpha(Col::Popup, 0.97f * alpha), rounding);
    draw->AddRect(min, max, WithAlpha(Col::Border, alpha), rounding);
    draw->AddRectFilled(ImVec2(min.x + S(8.0f), min.y + S(9.0f)), ImVec2(min.x + S(11.0f), max.y - S(9.0f)), WithAlpha(color, alpha), S(2.0f));
    draw->AddText(FontSemibold, ImGui::GetFontSize(), ImVec2(min.x + S(22.0f), min.y + S(11.0f)), WithAlpha(Col::Text, alpha), text, nullptr, wrapWidth);
}

// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
// the Themes tab's previews
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

void UI::ThemePreview(ImDrawList* draw, const ImVec2& min, const ImVec2& max, int theme, ImU32 main, ImU32 accent, float opacity)
{
    const Palette p = ThemePalette(theme, main, opacity);
    accent |= IM_COL32_A_MASK;
    const ImU32 accentHot = Mix(accent, IM_COL32(255, 255, 255, 255), 0.22f);
    const ImVec4 a4 = ImGui::ColorConvertU32ToFloat4(accent);
    const ImU32 onAccent = 0.2126f * a4.x + 0.7152f * a4.y + 0.0722f * a4.z > 0.5f ? IM_COL32(28, 20, 6, 255) : IM_COL32(250, 250, 252, 255);
    constexpr ImU32 WHITE = IM_COL32(255, 255, 255, 255);
    const float w = max.x - min.x, h = max.y - min.y;
    const auto at = [&](float x, float y) { return ImVec2(std::floor(min.x + w * x), std::floor(min.y + h * y)); };
    const auto bevel = [&](const ImVec2& a, const ImVec2& b, bool raised)
    {
        const ImU32 lit = raised ? p.light : p.shadow, dark = raised ? p.shadow : p.light;
        draw->AddLine(a, ImVec2(b.x - 1.0f, a.y), lit);
        draw->AddLine(a, ImVec2(a.x, b.y - 1.0f), lit);
        draw->AddLine(ImVec2(a.x, b.y - 1.0f), ImVec2(b.x, b.y - 1.0f), dark);
        draw->AddLine(ImVec2(b.x - 1.0f, a.y), ImVec2(b.x - 1.0f, b.y), dark);
    };
    draw->PushClipRect(min, max, true);

    // behind the window: a game scene (sky, sun, sand, walls) - the see-through themes show it
    Gradient(draw, min, max, IM_COL32(94, 155, 224, 255), IM_COL32(241, 215, 168, 255), 0.0f);
    draw->AddCircleFilled(at(0.78f, 0.2f), h * 0.09f, IM_COL32(255, 236, 170, 255), 24);
    draw->AddRectFilled(at(0.0f, 0.42f), at(0.28f, 1.0f), IM_COL32(217, 174, 116, 255));
    draw->AddRectFilled(at(0.30f, 0.34f), at(0.52f, 1.0f), IM_COL32(226, 188, 130, 255));
    draw->AddRectFilled(at(0.33f, 0.40f), at(0.49f, 0.44f), IM_COL32(194, 56, 46, 255));
    draw->AddRectFilled(at(0.56f, 0.46f), at(0.80f, 1.0f), IM_COL32(201, 152, 96, 255));
    draw->AddRectFilled(at(0.60f, 0.52f), at(0.67f, 0.72f), IM_COL32(34, 49, 63, 255));
    draw->AddRectFilled(at(0.82f, 0.38f), at(1.0f, 1.0f), IM_COL32(221, 181, 124, 255));
    Gradient(draw, at(0.0f, 0.80f), max, IM_COL32(185, 139, 84, 255), IM_COL32(147, 103, 58, 255), 0.0f);

    const ImVec2 wMin = at(0.06f, 0.08f), wMax = at(0.94f, 0.92f);
    const float ww = wMax.x - wMin.x, wh = wMax.y - wMin.y;
    const auto in = [&](float x, float y) { return ImVec2(std::floor(wMin.x + ww * x), std::floor(wMin.y + wh * y)); };
    const auto inBar = [&](float x, float y, float width, ImU32 color, float thick = 0.026f)
    {
        draw->AddRectFilled(in(x, y), ImVec2(wMin.x + ww * (x + width), wMin.y + wh * (y + thick)), color, wh * thick * 0.5f);
    };

    float r = h * 0.04f;          // the window's corners
    float contentTop = 0.18f;     // where the panels start (in the window, 0 - 1)
    float contentLeft = 0.04f;

    switch (theme)
    {
    case THEME_AURORA:
        draw->AddRectFilled(wMin, wMax, p.background, r);
        for (int i = 0; i < 26; ++i)   // stars
        {
            const float x = std::fmod(i * 0.6180339f, 1.0f), y = std::fmod(i * 0.3819660f + 0.13f, 1.0f);
            draw->AddCircleFilled(in(0.25f + x * 0.73f, 0.16f + y * 0.8f), std::max(0.8f, h * 0.005f * (1.0f + (i % 3))), WithAlpha(i % 2 ? accent : WHITE, 0.55f));
        }
        draw->AddRectFilled(wMin, in(1.0f, 0.1f), p.header, r, ImDrawFlags_RoundCornersTop);
        draw->AddLine(in(0.0f, 0.1f), in(1.0f, 0.1f), WithAlpha(accent, 0.8f));
        inBar(0.42f, 0.035f, 0.16f, accent, 0.03f);
        for (int i = 0; i < 5; ++i)   // the side bar's tiles
        {
            const ImVec2 a = in(0.025f, 0.16f + i * 0.13f), b = in(0.2f, 0.26f + i * 0.13f);
            draw->AddRectFilled(a, b, i == 0 ? Mix(p.hover, accent, 0.28f) : p.panel, h * 0.02f);
            draw->AddRect(a, b, i == 0 ? WithAlpha(accent, 0.38f) : p.border, h * 0.02f);
            inBar(0.075f, 0.2f + i * 0.13f, 0.1f, i == 0 ? p.text : p.textDim, 0.02f);
        }
        inBar(0.24f, 0.14f, 0.18f, accent, 0.032f);
        contentTop = 0.22f;
        contentLeft = 0.24f;
        break;

    case THEME_XP:
        r = h * 0.035f;
        draw->AddRectFilled(wMin, wMax, Mix(accent, IM_COL32(0, 0, 0, 255), 0.25f), r, ImDrawFlags_RoundCornersTop);   // the blue frame
        Gradient(draw, wMin, in(1.0f, 0.11f), accentHot, Mix(accent, IM_COL32(0, 0, 0, 255), 0.08f), r, ImDrawFlags_RoundCornersTop);
        draw->AddRectFilled(in(0.008f, 0.11f), ImVec2(wMax.x - ww * 0.008f, wMax.y - ww * 0.008f), p.background);
        inBar(0.04f, 0.035f, 0.22f, WHITE, 0.035f);
        draw->AddRectFilled(in(0.93f, 0.025f), in(0.975f, 0.085f), IM_COL32(210, 66, 30, 255), 2.0f);   // close
        draw->AddRect(in(0.93f, 0.025f), in(0.975f, 0.085f), WHITE, 2.0f);
        for (int i = 0; i < 5; ++i)   // tabs
        {
            const ImVec2 a = in(0.03f + i * 0.13f, i == 0 ? 0.14f : 0.155f), b = in(0.155f + i * 0.13f, 0.21f);
            draw->AddRectFilled(a, b, i == 0 ? p.panel : p.raised, 2.0f, ImDrawFlags_RoundCornersTop);
            draw->AddRect(a, ImVec2(b.x, b.y + 1.0f), p.border, 2.0f, ImDrawFlags_RoundCornersTop);
            if (i == 0)
                draw->AddRectFilled(a, ImVec2(b.x, a.y + 2.0f), IM_COL32(255, 200, 60, 255));
        }
        draw->AddRectFilled(in(0.02f, 0.21f), in(0.98f, 0.93f), p.panel);
        draw->AddRect(in(0.02f, 0.21f), in(0.98f, 0.93f), p.border);
        draw->AddRectFilled(in(0.0f, 0.94f), in(1.0f, 0.995f), p.background);   // the status bar
        inBar(0.03f, 0.955f, 0.12f, p.textDim, 0.02f);
        contentTop = 0.25f;
        break;

    case THEME_CLASSIC:
        r = 0.0f;
        draw->AddRectFilled(wMin, wMax, p.background);
        bevel(wMin, wMax, true);
        inBar(0.03f, 0.04f, 0.16f, p.text, 0.028f);
        inBar(0.21f, 0.045f, 0.1f, p.textDim, 0.02f);
        draw->AddRectFilled(in(0.94f, 0.03f), in(0.975f, 0.085f), p.background);
        bevel(in(0.94f, 0.03f), in(0.975f, 0.085f), true);
        for (int i = 0; i < 5; ++i)   // VGUI tabs
        {
            const ImVec2 a = in(0.025f + i * 0.13f, i == 0 ? 0.12f : 0.135f), b = in(0.15f + i * 0.13f, 0.19f);
            draw->AddRectFilled(a, b, i == 0 ? p.background : p.panel);
            draw->AddLine(a, ImVec2(b.x, a.y), p.light);
            draw->AddLine(a, ImVec2(a.x, b.y), p.light);
            draw->AddLine(ImVec2(b.x - 1.0f, a.y), ImVec2(b.x - 1.0f, b.y), p.shadow);
            inBar(0.045f + i * 0.13f, 0.15f, 0.08f, i == 0 ? accent : p.textDim, 0.02f);
        }
        bevel(in(0.02f, 0.19f), in(0.98f, 0.97f), true);
        contentTop = 0.23f;
        break;

    case THEME_GLASS:
        r = h * 0.07f;
        draw->AddRectFilled(wMin, wMax, p.background, r);
        draw->AddRect(wMin, wMax, WithAlpha(WHITE, 0.4f), r);
        draw->AddLine(ImVec2(wMin.x + r, wMin.y + 1.0f), ImVec2(wMax.x - r, wMin.y + 1.0f), WithAlpha(WHITE, 0.5f));
        inBar(0.05f, 0.06f, 0.14f, p.text, 0.03f);
        draw->AddRectFilled(in(0.24f, 0.035f), in(0.74f, 0.115f), p.panel, wh * 0.04f);   // the tabs' pill
        draw->AddRect(in(0.24f, 0.035f), in(0.74f, 0.115f), p.border, wh * 0.04f);
        draw->AddRectFilled(in(0.25f, 0.045f), in(0.36f, 0.105f), accent, wh * 0.03f);
        for (int i = 0; i < 3; ++i)
            inBar(0.39f + i * 0.11f, 0.065f, 0.07f, p.textDim, 0.02f);
        contentTop = 0.18f;
        break;

    default:   // Lootline
        draw->AddRectFilled(wMin, wMax, p.background, r);
        draw->AddRectFilled(wMin, in(1.0f, 0.12f), p.header, r, ImDrawFlags_RoundCornersTop);
        draw->AddLine(in(0.0f, 0.12f), in(1.0f, 0.12f), p.border);
        draw->AddRectFilled(in(0.03f, 0.03f), in(0.075f, 0.09f), accent, 2.0f);   // the logo
        inBar(0.09f, 0.045f, 0.12f, p.text, 0.03f);
        for (int i = 0; i < 4; ++i)
        {
            inBar(0.3f + i * 0.12f, 0.05f, 0.08f, i == 0 ? p.text : p.textDim, 0.022f);
            if (i == 0)
                inBar(0.29f, 0.105f, 0.1f, accent, 0.015f);
        }
        contentTop = 0.18f;
        break;
    }

    // the page: a panel of cards (left) and one with a button, a switch and a slider (right)
    const float panelR = theme == THEME_CLASSIC ? 0.0f : theme == THEME_XP ? 2.0f : theme == THEME_GLASS ? h * 0.035f : h * 0.025f;
    const auto panel = [&](const ImVec2& a, const ImVec2& b)
    {
        if (theme == THEME_CLASSIC)
        {
            draw->AddRectFilled(a, b, p.panel);
            bevel(a, b, false);
        }
        else
        {
            draw->AddRectFilled(a, b, p.panel, panelR);
            draw->AddRect(a, b, p.border, panelR);
        }
    };

    const float split = contentLeft + (0.96f - contentLeft) * 0.58f;
    panel(in(contentLeft, contentTop), in(split - 0.015f, 0.9f));
    panel(in(split + 0.01f, contentTop), in(0.96f, 0.9f));

    static constexpr ImU32 RARITIES[] = { IM_COL32(228, 174, 57, 255), IM_COL32(235, 75, 75, 255), IM_COL32(211, 44, 230, 255),
        IM_COL32(136, 71, 255, 255), IM_COL32(75, 105, 255, 255), IM_COL32(94, 152, 217, 255) };
    const float gridLeft = contentLeft + 0.02f, gridRight = split - 0.035f;
    const float cell = (gridRight - gridLeft) / 3.0f;

    for (int i = 0; i < 6; ++i)
    {
        const float x = gridLeft + (i % 3) * cell, y = contentTop + 0.05f + (i / 3) * 0.33f;
        const ImVec2 a = in(x, y), b = in(x + cell - 0.012f, y + 0.29f);
        const ImVec2 imageMax = in(x + cell - 0.012f, y + 0.19f);
        const float cardR = theme == THEME_CLASSIC ? 0.0f : panelR;
        draw->AddRectFilled(a, b, theme == THEME_CLASSIC ? p.background : p.raised, cardR);
        Gradient(draw, ImVec2(a.x + 1.0f, a.y + 1.0f), ImVec2(b.x - 1.0f, imageMax.y), Mix(p.raised | IM_COL32_A_MASK, RARITIES[i], 0.75f),
            Mix(p.raised | IM_COL32_A_MASK, RARITIES[i], 0.15f), cardR, ImDrawFlags_RoundCornersTop);
        draw->AddRectFilled(ImVec2(a.x + 2.0f, imageMax.y - 2.0f), ImVec2(b.x - 2.0f, imageMax.y), RARITIES[i]);
        inBar(x + 0.01f, y + 0.215f, cell * 0.6f, i == 0 && theme == THEME_XP ? accent : p.text, 0.022f);

        if (theme == THEME_CLASSIC)
            bevel(a, b, i != 0);
        else if (i == 0)
            draw->AddRect(a, b, theme == THEME_GLASS ? WHITE : accent, cardR, 0, 1.5f);
        else
            draw->AddRect(a, b, p.border, cardR);
    }

    // the right panel: a heading, the button, a switch / check box, a slider
    const float rx = split + 0.03f, rw = 0.96f - split - 0.04f;
    inBar(rx, contentTop + 0.05f, rw * 0.5f, theme == THEME_CLASSIC || theme == THEME_AURORA ? accent : p.text, 0.026f);
    const ImVec2 buttonMin = in(rx, contentTop + 0.13f), buttonMax = in(rx + rw, contentTop + 0.23f);

    switch (theme)
    {
    case THEME_XP:
        Gradient(draw, buttonMin, buttonMax, IM_COL32(126, 211, 106, 255), IM_COL32(47, 138, 34, 255), 2.0f);
        draw->AddRect(buttonMin, buttonMax, IM_COL32(30, 90, 20, 255), 2.0f);
        break;
    case THEME_CLASSIC:
        draw->AddRectFilled(buttonMin, buttonMax, Mix(p.background, accent, 0.18f));
        bevel(buttonMin, buttonMax, true);
        break;
    default:
    {
        const float br = theme == THEME_GLASS ? (buttonMax.y - buttonMin.y) * 0.5f : panelR;
        draw->AddRectFilled(buttonMin, buttonMax, accent, br);
        break;
    }
    }

    inBar(rx + rw * 0.3f, contentTop + 0.17f, rw * 0.4f, theme == THEME_XP ? WHITE : theme == THEME_CLASSIC ? accent : onAccent, 0.022f);

    // a switch (a check box in XP / CS 1.6), on
    const float rowY = contentTop + 0.32f;
    inBar(rx, rowY, rw * 0.45f, p.textDim, 0.022f);

    if (theme == THEME_XP || theme == THEME_CLASSIC)
    {
        const ImVec2 a = in(rx + rw - 0.05f, rowY - 0.018f), b(a.x + wh * 0.06f, a.y + wh * 0.06f);
        draw->AddRectFilled(a, b, theme == THEME_XP ? WHITE : p.panel);
        if (theme == THEME_XP)
            draw->AddRect(a, b, IM_COL32(28, 81, 128, 255));
        else
            bevel(a, b, false);
        const ImVec2 tick[] = { ImVec2(a.x + (b.x - a.x) * 0.22f, a.y + (b.y - a.y) * 0.52f), ImVec2(a.x + (b.x - a.x) * 0.42f, a.y + (b.y - a.y) * 0.72f),
            ImVec2(a.x + (b.x - a.x) * 0.78f, a.y + (b.y - a.y) * 0.28f) };
        draw->AddPolyline(tick, 3, theme == THEME_XP ? IM_COL32(33, 161, 33, 255) : accent, 0, 1.5f);
    }
    else
    {
        const ImVec2 a = in(rx + rw - 0.09f, rowY - 0.02f), b = in(rx + rw, rowY + 0.045f);
        draw->AddRectFilled(a, b, accent, (b.y - a.y) * 0.5f);
        draw->AddCircleFilled(ImVec2(b.x - (b.y - a.y) * 0.5f, (a.y + b.y) * 0.5f), (b.y - a.y) * 0.34f, WHITE, 16);
    }

    // a slider, two thirds along
    const float sliderY = contentTop + 0.47f;
    inBar(rx, sliderY - 0.06f, rw * 0.35f, p.textDim, 0.022f);
    const ImVec2 s0 = in(rx, sliderY), s1 = in(rx + rw, sliderY), sMid = in(rx + rw * 0.66f, sliderY);
    draw->AddLine(s0, s1, theme == THEME_CLASSIC ? p.shadow : p.border, std::max(1.0f, h * 0.012f));
    draw->AddLine(s0, sMid, accent, std::max(1.0f, h * 0.012f));

    if (theme == THEME_XP || theme == THEME_CLASSIC)
    {
        const ImVec2 a(sMid.x - h * 0.012f, sMid.y - h * 0.03f), b(sMid.x + h * 0.012f, sMid.y + h * 0.03f);
        draw->AddRectFilled(a, b, theme == THEME_XP ? p.raised : p.background, theme == THEME_XP ? 1.5f : 0.0f);
        if (theme == THEME_CLASSIC)
            bevel(a, b, true);
        else
            draw->AddRect(a, b, IM_COL32(0, 60, 116, 255), 1.5f);
    }
    else
    {
        draw->AddCircleFilled(sMid, h * 0.022f, WHITE, 16);
        draw->AddCircle(sMid, h * 0.022f, accent, 16, 1.5f);
    }

    // two more lines of text
    inBar(rx, contentTop + 0.56f, rw * 0.8f, p.textFaint, 0.02f);
    inBar(rx, contentTop + 0.61f, rw * 0.6f, p.textFaint, 0.02f);

    draw->PopClipRect();
}
