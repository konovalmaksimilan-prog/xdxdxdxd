#include "themes_page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "../menu.h"
#include "../ui/ui.h"
#include "../ui_scale.h"
#include "../../config/config.h"

using UiScale::S;

namespace
{
    struct ThemeInfo
    {
        const char* name;
        const char* about;
    };

    // Config::menu.themes' order
    constexpr ThemeInfo THEMES[Config::THEME_COUNT] = {
        { "Lootline##theme", "Dark, gold and rounded - the original." },
        { "Aurora##theme", "See-through indigo glass, the tabs down the side." },
        { "Windows XP##theme", "Luna's blue title bar, the beige window, green buttons." },
        { "CS 1.6 / old Steam##theme", "Olive VGUI, bevelled buttons, Tahoma." },
        { "Frosted glass##theme", "The game blurred behind see-through panels." },
    };

    bool g_showDetails = false;

    // "Windows XP##theme" -> the translated "Windows XP"
    std::string Visible(const char* label)
    {
        const char* end = std::strstr(label, "##");
        return tr((end ? std::string(label, end) : std::string(label)).c_str());
    }

    ImU32 RgbOf(int rgb)
    {
        return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
    }

    void Dirty()
    {
        MenuState::MarkDirty();
    }

    void Switch(const char* label, bool* value)
    {
        if (UI::Toggle(label, value))
            Dirty();
    }

    // A float slider with its number (`format`), rounded to `step`. True = changed.
    bool Tune(const char* id, const char* label, float* value, float minValue, float maxValue, float step, const char* format)
    {
        char text[24];
        snprintf(text, sizeof(text), format, *value);

        if (!UI::Slider(id, label, value, minValue, maxValue, text))
            return false;

        *value = std::clamp(std::round(*value / step) * step, minValue, maxValue);
        Dirty();
        return true;
    }

    // An int slider (0xRRGGBB colours aside): its number with `suffix`.
    bool TuneInt(const char* id, const char* label, int* value, int minValue, int maxValue, const char* suffix)
    {
        float number = static_cast<float>(*value);
        char text[24];
        snprintf(text, sizeof(text), "%d%s", *value, suffix);

        if (!UI::Slider(id, label, &number, static_cast<float>(minValue), static_cast<float>(maxValue), text))
            return false;

        const int next = std::clamp(static_cast<int>(std::lround(number)), minValue, maxValue);

        if (next == *value)
            return false;

        *value = next;
        Dirty();
        return true;
    }

    // a 0xRRGGBB colour: its name, then CS2-style RGB fields with the swatch (true = changed)
    bool ColourRow(const char* name, const char* id, int* rgbValue, bool enabled = true)
    {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(UI::Col::TextDim), "%s", tr(name));
        float rgb[3] = { static_cast<float>((*rgbValue >> 16) & 0xFF) / 255.0f, static_cast<float>((*rgbValue >> 8) & 0xFF) / 255.0f,
            static_cast<float>(*rgbValue & 0xFF) / 255.0f };

        ImGui::BeginDisabled(!enabled);
        ImGui::SetNextItemWidth(-FLT_MIN);
        const bool changed = ImGui::ColorEdit3(id, rgb, ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_InputRGB | ImGuiColorEditFlags_Uint8);
        ImGui::EndDisabled();

        if (changed)
        {
            const auto channel = [](float value) { return static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); };
            *rgbValue = (channel(rgb[0]) << 16) | (channel(rgb[1]) << 8) | channel(rgb[2]);
            Dirty();
        }

        return changed;
    }

    // ── the picker: a live preview of each theme in its own settings; click one to use it ──
    void RenderPicker()
    {
        if (!UI::BeginPanel("##themes_pick", ImVec2(0.0f, 0.0f), "Themes"))
        {
            UI::EndPanel();
            return;
        }

        const float gap = S(12.0f);
        const float width = std::floor((ImGui::GetContentRegionAvail().x - gap) * 0.5f);
        const float inset = S(6.0f);
        const float preview = std::floor((width - inset * 2.0f) * 0.62f);
        const float fontSize = ImGui::GetFontSize();
        const float aboutSize = fontSize * 0.8f;
        const float height = inset + preview + S(8.0f) + fontSize + S(4.0f) + aboutSize * 2.4f + S(8.0f);
        ImDrawList* draw = ImGui::GetWindowDrawList();

        for (int i = 0; i < Config::THEME_COUNT; ++i)
        {
            if (i % 2)
                ImGui::SameLine(0.0f, gap);

            ImGui::PushID(i);
            const bool clicked = ImGui::InvisibleButton("##theme_tile", ImVec2(width, height));
            const bool hovered = ImGui::IsItemHovered();
            ImGui::PopID();

            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            const Config::theme_t& theme = Config::menu.themes[i];
            const bool current = Config::menu.menuStyle == i;
            const float rounding = UI::Round(10.0f);

            draw->AddRectFilled(min, max, current ? UI::Col::Hover : UI::Col::Raised, rounding);

            const ImVec2 previewMin(min.x + inset, min.y + inset);
            const ImVec2 previewMax(max.x - inset, min.y + inset + preview);
            UI::ThemePreview(draw, previewMin, previewMax, i, RgbOf(theme.main), RgbOf(theme.accent), static_cast<float>(theme.opacity) / 100.0f);

            const std::string name = Visible(THEMES[i].name);
            const float textY = previewMax.y + S(8.0f);
            draw->AddText(UI::FontSemibold, fontSize, ImVec2(min.x + S(10.0f), textY), current ? UI::Col::Accent : UI::Col::Text, name.c_str());
            draw->AddText(UI::FontText, aboutSize, ImVec2(min.x + S(10.0f), textY + fontSize + S(4.0f)), UI::Col::TextDim, tr(THEMES[i].about),
                nullptr, width - S(20.0f));

            // the one in use: a chip on its preview
            if (current)
            {
                const char* inUse = tr("In use");
                const float chipSize = fontSize * 0.75f;
                const ImVec2 chipText = UI::FontSemibold->CalcTextSizeA(chipSize, FLT_MAX, 0.0f, inUse);
                const ImVec2 chipMax(previewMax.x - S(6.0f), previewMin.y + S(6.0f) + chipText.y + S(6.0f));
                const ImVec2 chipMin(chipMax.x - chipText.x - S(14.0f), previewMin.y + S(6.0f));
                draw->AddRectFilled(chipMin, chipMax, UI::Col::Accent, (chipMax.y - chipMin.y) * 0.5f);
                draw->AddText(UI::FontSemibold, chipSize, ImVec2(chipMin.x + S(7.0f), chipMin.y + S(3.0f)), UI::Col::OnAccent, inUse);
            }

            if (current)
                draw->AddRect(min, max, UI::Col::Accent, rounding, 0, S(2.0f));
            else
                draw->AddRect(min, max, hovered ? UI::WithAlpha(UI::Col::Accent, 0.6f) : UI::Col::Border, rounding);

            if (hovered && !current)
                ImGui::SetTooltip("%s", tr("Use this theme"));

            if (clicked && !current)
            {
                Config::menu.menuStyle = i;
                Dirty();
            }
        }

        UI::Note("Each theme keeps its own settings - change a theme's tabs, colours or background and the others stay as they are.");
        UI::EndPanel();
    }

    // ── the theme in use's settings ──
    void RenderSettings()
    {
        const int index = std::clamp(Config::menu.menuStyle, 0, Config::THEME_COUNT - 1);
        Config::theme_t& t = Config::menu.themes[index];
        const std::string name = Visible(THEMES[index].name);
        char title[128];
        snprintf(title, sizeof(title), "%s: %s", name.c_str(), tr("its settings"));

        if (!UI::BeginPanel("##themes_edit", ImVec2(0.0f, 0.0f), title))
        {
            UI::EndPanel();
            return;
        }

        UI::SectionTitle("Layout");
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(UI::Col::TextDim), "%s", tr("Tabs"));
        static constexpr const char* places[] = { "Top##tabs", "Left##tabs", "Right##tabs" };
        if (UI::Segmented("##theme_tabs", places, &t.tabs))
            Dirty();

        Switch(t.tabs == 0 ? "Icons only (the name when you point at one)##theme_icons" : "Icons only (a slim side bar)##theme_icons", &t.iconsOnly);

        UI::SectionTitle("Colours");
        ColourRow("Window colour", "##theme_main", &t.main);
        ColourRow("Accent colour", "##theme_accent", &t.accent, !t.accentRgb);
        Switch("RGB - the accent goes round the colours##theme_rgb", &t.accentRgb);
        TuneInt("##theme_opacity", "How solid (less: the game shows through)", &t.opacity, 40, 100, "%");
        Switch("Blur the game behind the menu##theme_blur", &t.blur);

        if (t.blur)
            TuneInt("##theme_blur_strength", "Blur", &t.blurStrength, 1, 4, "");

        char reset[128];
        snprintf(reset, sizeof(reset), "%s##theme_reset", tr("Back to the theme's own look"));
        if (UI::Button(reset, ImVec2(-1.0f, 0.0f), UI::Kind::Ghost))
        {
            t = Config::DefaultTheme(index);
            Dirty();
        }

        UI::SectionTitle("Background");
        Switch("Stars in the background##theme_stars", &t.stars);

        if (t.stars)
        {
            TuneInt("##theme_star_density", "Star density", &t.starDensity, 0, 100, "%");
            Tune("##theme_star_speed", "Star speed", &t.starSpeed, 0.05f, 5.0f, 0.05f, "%.2fx");
        }

        Switch("God rays##theme_rays", &t.rays);
        Switch("Northern lights##theme_lights", &t.lights);

        UI::SectionTitle("Motion");
        Switch("Light sweep on tabs##theme_sweep", &t.tabSweep);
        Switch("Light sweep on cards##theme_sheen", &t.cardSheen);
        Switch("Reduced motion##theme_reduced", &t.reducedMotion);
        UI::Hint("Reduced motion: nothing moves - no light sweeps, the stars, rays and lights stand still.");

        UI::SectionTitle("Background details");
        UI::Toggle("Show the details##theme_details", &g_showDetails);

        if (g_showDetails)
        {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(UI::Col::TextDim), "%s", tr("Stars"));
            Tune("##theme_star_size", "Size", &t.starSize, 0.4f, 2.5f, 0.05f, "%.2fx");
            Tune("##theme_star_twinkle", "Twinkle", &t.starTwinkle, 0.0f, 2.0f, 0.05f, "%.2fx");
            Tune("##theme_star_white", "Colour (accent - white)", &t.starWhite, 0.0f, 1.0f, 0.05f, "%.2f");
            Switch("Shooting stars##theme_shooting", &t.shootingStars);

            if (t.shootingStars)
                Tune("##theme_shooting_rate", "How often", &t.shootingRate, 0.2f, 5.0f, 0.1f, "%.1fx");

            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(UI::Col::TextDim), "%s", tr("God rays"));

            if (UI::Stepper("##theme_ray_count", "Rays", &t.rayCount, 1, 9))
                Dirty();

            Tune("##theme_ray_strength", "Strength", &t.rayStrength, 0.2f, 3.0f, 0.05f, "%.2fx");
            Tune("##theme_ray_speed", "Speed", &t.raySpeed, 0.0f, 3.0f, 0.05f, "%.2fx");
            Tune("##theme_ray_width", "Width", &t.rayWidth, 0.4f, 2.5f, 0.05f, "%.2fx");
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(UI::Col::TextDim), "%s", tr("They start from"));
            static constexpr const char* sources[] = { "Top left##ray_src", "Top middle##ray_src", "Top right##ray_src" };
            if (UI::Segmented("##theme_ray_source", sources, &t.raySource))
                Dirty();

            Switch("A glow where they start##theme_ray_glow", &t.rayGlow);
            Switch("Dust in the rays##theme_ray_dust", &t.rayDust);

            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(UI::Col::TextDim), "%s", tr("Northern lights"));
            Tune("##theme_lights_strength", "Strength", &t.lightsStrength, 0.2f, 3.0f, 0.05f, "%.2fx");
            Tune("##theme_lights_speed", "Speed", &t.lightsSpeed, 0.0f, 3.0f, 0.05f, "%.2fx");

            if (UI::Button("Reset the details##theme_details_reset", ImVec2(-1.0f, 0.0f), UI::Kind::Ghost))
            {
                const Config::theme_t d = Config::DefaultTheme(index);
                t.starSize = d.starSize;
                t.starTwinkle = d.starTwinkle;
                t.starWhite = d.starWhite;
                t.shootingStars = d.shootingStars;
                t.shootingRate = d.shootingRate;
                t.rayCount = d.rayCount;
                t.rayStrength = d.rayStrength;
                t.raySpeed = d.raySpeed;
                t.rayWidth = d.rayWidth;
                t.raySource = d.raySource;
                t.rayGlow = d.rayGlow;
                t.rayDust = d.rayDust;
                t.lightsStrength = d.lightsStrength;
                t.lightsSpeed = d.lightsSpeed;
                Dirty();
            }
        }

        UI::EndPanel();
    }
}

void RenderThemesPage()
{
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float left = std::floor((available.x - ImGui::GetStyle().ItemSpacing.x) * 0.52f);

    if (ImGui::BeginChild("##themes_left", ImVec2(left, available.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
        RenderPicker();
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("##themes_right", ImVec2(0.0f, available.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
        RenderSettings();
    ImGui::EndChild();
}
