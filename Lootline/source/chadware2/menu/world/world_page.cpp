#include "world_page.h"

#include <Windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../menu.h"
#include "../ui/ui.h"
#include "../ui_scale.h"
#include "../../config/config.h"
#include "../../features/world/world.h"
#include "../../features/world/combat_fx.h"
#include "../../features/world/map_weather.h"
#include "../../features/world/neon.h"
#include "../../features/effects/effects.h"
#include "../../features/skinchanger/skinchanger.h"
#include "../../features/skinchanger/item_schema.h"
#include "../../features/skinchanger/model_check.h"
#include "../../features/skinchanger/workshop_models.h"
#include "../../features/unboxer/cases.h"
#include "../../features/unboxer/unboxer.h"
#include "../../features/model_preview/model_preview.h"
#include "../../features/model_preview/model_preview_widget.h"
#include "../skinchanger/images/skin_images.h"

namespace
{
    // A float slider with its number (`format`), rounded to `step`; marks the config changed. True = changed.
    bool Tune(const char* id, const char* label, float* value, float minValue, float maxValue, float step, const char* format)
    {
        char text[24];
        snprintf(text, sizeof(text), format, *value);

        if (!UI::Slider(id, label, value, minValue, maxValue, text))
            return false;

        *value = std::clamp(std::round(*value / step) * step, minValue, maxValue);
        MenuState::MarkDirty();
        return true;
    }

    // "More settings" under a panel (the finer ones, folded away). True = open.
    bool MoreSettings(const char* id, bool* open)
    {
        char label[64];
        snprintf(label, sizeof(label), "%s##%s", tr(*open ? "Fewer settings" : "More settings"), id);

        if (UI::Button(label, ImVec2(-1.0f, 0.0f), UI::Kind::Ghost))
            *open = !*open;

        return *open;
    }

    void Warning(const char* text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, UI::Col::Danger);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(tr(text));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }

    bool RgbRow(const char* id, int* rgb);   // a colour picker row (below)

    // CS2's own effects around you, following you through the map
    void RenderWeather()
    {
        if (!UI::BeginPanel("##world_weather", ImVec2(0.0f, 0.0f), "Weather"))
        {
            UI::EndPanel();
            return;
        }

        if (UI::Toggle("Weather around me##weather_on", &Config::menu.weatherOn, World::ParticlesAvailable()))
            MenuState::MarkDirty();

        if (!World::ParticlesAvailable())
            Warning("Couldn't find the game's particle functions - a CS2 update changed them.");

        if (Config::menu.weatherOn)
        {
            // the kinds as wrapping buttons (rows of four)
            const float quarter = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 3.0f) / 4.0f);

            for (int i = 0; i < World::WEATHER_COUNT; ++i)
            {
                if (i % 4)
                    ImGui::SameLine();

                char label[48];
                snprintf(label, sizeof(label), "%s##weather_%d", tr(World::WEATHER_NAMES[i]), i);
                const bool current = Config::menu.weatherType == i;
                const bool last = i % 4 == 3 || i == World::WEATHER_COUNT - 1;

                if (UI::Button(label, ImVec2(last && i % 4 == 3 ? -1.0f : quarter, 0.0f), current ? UI::Kind::Primary : UI::Kind::Secondary))
                {
                    Config::menu.weatherType = i;
                    MenuState::MarkDirty();
                }
            }

            if (UI::Stepper("##weather_density", "How far around me", &Config::menu.weatherDensity, 1, 3))
                MenuState::MarkDirty();

            if (UI::Stepper("##weather_amount", "Amount", &Config::menu.weatherAmount, 1, 6))
                MenuState::MarkDirty();

            UI::Hint("Only on your screen, in a match. Rain and Storm are drawn over the game (CS2 has no rain any more); the rest are CS2's own effects - more = heavier: if your FPS drops, lower Amount.");

            static bool more = false;
            if (MoreSettings("weather_more", &more))
            {
                Tune("##adv_weather_height", "Height", &Config::menu.weatherHeight, -100.0f, 300.0f, 5.0f, "%+.0f");
                Tune("##adv_weather_spread", "Spread", &Config::menu.weatherSpread, 0.5f, 2.0f, 0.05f, "%.2fx");
                Tune("##adv_weather_rate", "Bursts / restarts", &Config::menu.weatherBurstRate, 0.25f, 4.0f, 0.05f, "%.2fx");
                Tune("##adv_rain_darken", "Rain: how dark the sky gets", &Config::menu.rainDarken, 0.0f, 0.7f, 0.01f, "%.2f");

                float cap = static_cast<float>(Config::menu.weatherCap);
                if (Tune("##adv_weather_cap", "At most (FPS guard)", &cap, 8.0f, 160.0f, 1.0f, "%.0f"))
                    Config::menu.weatherCap = static_cast<int>(cap);

                UI::Hint("Spread: the gap between the effects. At most: never more effects than this - lower it if your FPS drops.");
            }
        }
        UI::EndPanel();
    }

    // CS2's own map weather from the Cobblestone update (features/world/map_weather): frost on players, wet ground
    void PercentSlider(const char* id, const char* label, float* value)
    {
        char text[16];
        snprintf(text, sizeof(text), "%.0f%%", *value * 100.0f);

        if (UI::Slider(id, label, value, 0.0f, 1.0f, text))
        {
            *value = std::round(*value * 20.0f) / 20.0f;
            MenuState::MarkDirty();
        }
    }

    // a row of buttons, one picked (`labels` translated, ids from `id`)
    void PickRow(const char* id, std::span<const char* const> labels, int* value)
    {
        const int count = static_cast<int>(labels.size());
        const float width = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * static_cast<float>(count - 1)) /
            static_cast<float>(count));

        for (int i = 0; i < count; ++i)
        {
            if (i)
                ImGui::SameLine();

            char label[64];
            snprintf(label, sizeof(label), "%s##%s_%d", tr(labels[i]), id, i);

            if (UI::Button(label, ImVec2(i == count - 1 ? -1.0f : width, 0.0f), *value == i ? UI::Kind::Primary : UI::Kind::Secondary))
            {
                *value = i;
                MenuState::MarkDirty();
            }
        }
    }

    void RenderFrost()
    {
        if (!UI::BeginPanel("##world_frost", ImVec2(0.0f, 0.0f), "Frost"))
        {
            UI::EndPanel();
            return;
        }

        auto& m = Config::menu;
        const bool available = MapWeather::Available();
        const bool hook = MapWeather::FrostHookInstalled();

        if (!available)
            Warning("Couldn't find CS2's map weather - a CS2 update changed it.");

        if (UI::Toggle("Frost on players##frost_on", &m.frostOn, available || hook))
            MenuState::MarkDirty();

        if (m.frostOn)
        {
            char amountText[24];
            if (m.frostAmount <= 0.001f)
                snprintf(amountText, sizeof(amountText), "%s", tr("CS2's own"));
            else
                snprintf(amountText, sizeof(amountText), "%.0f%%", m.frostAmount * 100.0f);

            if (UI::Slider("##frost_amount", "Frost amount", &m.frostAmount, 0.0f, 1.0f, amountText))
            {
                m.frostAmount = std::round(m.frostAmount * 20.0f) / 20.0f;
                MenuState::MarkDirty();
            }

            if (!hook)
                Warning("Frost amount and the extras below aren't available (a CS2 update changed them) - CS2's own frost still works.");

            UI::SectionTitle("Who ices over");
            static constexpr const char* WHO[] = { "Everyone", "Enemies", "My team", "Only me" };
            PickRow("frost_who", WHO, &m.frostWho);

            bool changed = UI::Toggle("Melt indoors##frost_melt", &m.frostMelt);
            changed |= UI::Toggle("Ice hits - enemies you hit ice over##frost_ice_hits", &m.frostIceHits, hook);
            changed |= UI::Toggle("Health frost - icier the less health##frost_health", &m.frostHealth, hook);
            changed |= UI::Toggle("Frozen kills - your kills freeze solid##frost_kills", &m.frostKills, hook);
            changed |= UI::Toggle("Pulse##frost_pulse", &m.frostPulse, hook);

            if (changed)
                MenuState::MarkDirty();

            UI::Hint("CS2's own frost on any map: under the open sky players slowly ice over, indoors it melts as they move. Enemies + CS2's own = the campers freeze. Melt indoors off: the frost stays. Only on your screen.");
        }

        if (UI::Toggle("Frozen characters in the main menu##frost_menu_agent", &m.frostMenuAgent, hook))
            MenuState::MarkDirty();

        UI::EndPanel();
    }

    // the guns World -> Frost on guns offers (CS2's item definitions)
    struct FrostGun
    {
        int definition;
        const char* name;
    };

    constexpr FrostGun FROST_GUNS[] = {
        { 7, "AK-47" }, { 16, "M4A4" }, { 60, "M4A1-S" }, { 9, "AWP" }, { 4, "Glock-18" }, { 61, "USP-S" }, { 32, "P2000" }, { 1, "Desert Eagle" },
        { 36, "P250" }, { 3, "Five-SeveN" }, { 30, "Tec-9" }, { 63, "CZ75-Auto" }, { 2, "Dual Berettas" }, { 64, "R8 Revolver" }, { 13, "Galil AR" },
        { 10, "FAMAS" }, { 39, "SG 553" }, { 8, "AUG" }, { 40, "SSG 08" }, { 38, "SCAR-20" }, { 11, "G3SG1" }, { 17, "MAC-10" }, { 34, "MP9" },
        { 33, "MP7" }, { 23, "MP5-SD" }, { 24, "UMP-45" }, { 19, "P90" }, { 26, "PP-Bizon" }, { 35, "Nova" }, { 25, "XM1014" }, { 27, "MAG-7" },
        { 29, "Sawed-Off" }, { 14, "M249" }, { 28, "Negev" }, { 31, "Zeus x27" },
    };

    bool FrostPicked(int definition)
    {
        const auto& list = Config::menu.frostWeapons;
        return std::find(list.begin(), list.end(), definition) != list.end();
    }

    void SetFrostPicked(int definition, bool on)
    {
        auto& list = Config::menu.frostWeapons;
        list.erase(std::remove(list.begin(), list.end(), definition), list.end());

        if (on)
            list.push_back(definition);

        MenuState::MarkDirty();
    }

    // one click per gun: iced or not (any gun - your Lootline items or not), plus the knife and your hands
    void RenderFrostGuns()
    {
        if (!UI::BeginPanel("##world_frost_guns", ImVec2(0.0f, 0.0f), "Ice on guns & hands"))
        {
            UI::EndPanel();
            return;
        }

        auto& m = Config::menu;
        const float half = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);

        // the hands: both parts in Frost (World -> Hands has them one by one)
        const bool hands = m.gloveLook == Neon::HAND_LOOK_FROST && m.sleeveLook == Neon::HAND_LOOK_FROST;
        if (UI::Button(hands ? "Hands: iced##frost_hands" : "Hands##frost_hands", ImVec2(half, 0.0f), hands ? UI::Kind::Primary : UI::Kind::Secondary))
        {
            m.gloveLook = m.sleeveLook = hands ? 0 : Neon::HAND_LOOK_FROST;
            MenuState::MarkDirty();
        }

        ImGui::SameLine();

        const bool knives = FrostPicked(MapWeather::FROST_ANY_KNIFE);
        if (UI::Button(knives ? "Knife: iced##frost_knife" : "Knife##frost_knife", ImVec2(-1.0f, 0.0f), knives ? UI::Kind::Primary : UI::Kind::Secondary))
            SetFrostPicked(MapWeather::FROST_ANY_KNIFE, !knives);

        const float quarter = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 3.0f) / 4.0f);
        constexpr int COUNT = static_cast<int>(std::size(FROST_GUNS));

        for (int i = 0; i < COUNT; ++i)
        {
            if (i % 4)
                ImGui::SameLine();

            const bool picked = FrostPicked(FROST_GUNS[i].definition);
            char label[48];
            snprintf(label, sizeof(label), "%s##frost_gun_%d", FROST_GUNS[i].name, FROST_GUNS[i].definition);

            if (UI::Button(label, ImVec2(i % 4 == 3 ? -1.0f : quarter, 0.0f), picked ? UI::Kind::Primary : UI::Kind::Secondary))
                SetFrostPicked(FROST_GUNS[i].definition, !picked);
        }

        if (UI::Button("All guns##frost_all", ImVec2(half, 0.0f), UI::Kind::Ghost))
        {
            for (const FrostGun& gun : FROST_GUNS)
                if (!FrostPicked(gun.definition))
                    m.frostWeapons.push_back(gun.definition);

            MenuState::MarkDirty();
        }

        ImGui::SameLine();

        if (UI::Button("None##frost_none", ImVec2(-1.0f, 0.0f), UI::Kind::Ghost))
        {
            m.frostWeapons.clear();
            if (hands)
                m.gloveLook = m.sleeveLook = 0;
            MenuState::MarkDirty();
        }

        if (!Neon::HookActive())
            Warning("The material looks aren't working (Neon) - ice on guns and hands can't show.");

        UI::Hint("Click a gun to ice it, click again to take it off - in a match, while it's in your hands. Works on any gun, not only Lootline's. Melt indoors (Frost) takes the ice off while you're under a roof. One gun only: Inventory -> it -> Material -> Frost.");
        UI::EndPanel();
    }

    void RenderWet()
    {
        if (!UI::BeginPanel("##world_wet", ImVec2(0.0f, 0.0f), "Wet ground"))
        {
            UI::EndPanel();
            return;
        }

        auto& m = Config::menu;
        const bool available = MapWeather::Available();

        if (!available)
            Warning("Couldn't find CS2's map weather - a CS2 update changed it.");

        if (UI::Toggle("Wet ground##wet_on", &m.wetOn, available))
            MenuState::MarkDirty();

        if (m.wetOn)
        {
            PercentSlider("##wetness", "Wetness", &m.wetness);
            PercentSlider("##wet_rain", "Rain", &m.wetRain);
            PercentSlider("##wet_ripples", "Puddle ripples", &m.wetRipples);

            bool changed = UI::Toggle("Wet players##wet_players", &m.wetPlayers, MapWeather::FrostHookInstalled());
            changed |= UI::Toggle("Only under the open sky##wet_roofs", &m.wetRoofs);

            static bool more = false;
            if (MoreSettings("wet_more", &more))
            {
                changed |= Tune("##wet_direction", "Ripple direction", &m.wetRippleDirection, 0.0f, 360.0f, 5.0f, "%.0f");
                changed |= Tune("##wet_drying", "Drying", &m.wetDrying, 0.0f, 1.0f, 0.05f, "%.2f");
            }

            if (changed)
                MenuState::MarkDirty();

            UI::Hint("CS2's own rain system on any map: wet, shiny ground and rippling puddles. Drying at 0 keeps it wet. Only under the open sky needs the map's own rain data - leave it off if nothing gets wet. For falling rain too, pick Rain under Weather.");
        }

        UI::EndPanel();
    }
}

namespace
{
    // the map's sky tint / brightness and the world's brightness (exposure): night mode and the like
    void RenderColours()
    {
        if (!UI::BeginPanel("##world_colours", ImVec2(0.0f, 0.0f), "Colours"))
        {
            UI::EndPanel();
            return;
        }

        bool changed = UI::Toggle("Sky colour##sky_on", &Config::menu.skyColourOn);

        if (Config::menu.skyColourOn)
        {
            float rgb[3] = { static_cast<float>((Config::menu.skyColour >> 16) & 0xFF) / 255.0f, static_cast<float>((Config::menu.skyColour >> 8) & 0xFF) / 255.0f,
                static_cast<float>(Config::menu.skyColour & 0xFF) / 255.0f };
            ImGui::SetNextItemWidth(-FLT_MIN);

            if (ImGui::ColorEdit3("##sky_colour", rgb, ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_InputRGB | ImGuiColorEditFlags_Uint8))
            {
                const auto channel = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
                Config::menu.skyColour = (channel(rgb[0]) << 16) | (channel(rgb[1]) << 8) | channel(rgb[2]);
                changed = true;
            }

            changed |= UI::Toggle("Light the map in it too##sky_lighting", &Config::menu.skyLightingToo);

            char skyText[16];
            snprintf(skyText, sizeof(skyText), "%.2f", Config::menu.skyBrightness);
            if (UI::Slider("##sky_brightness", "Sky brightness", &Config::menu.skyBrightness, 0.0f, 3.0f, skyText))
            {
                Config::menu.skyBrightness = std::round(Config::menu.skyBrightness * 20.0f) / 20.0f;
                changed = true;
            }
        }

        changed |= UI::Toggle("World brightness##brightness_on", &Config::menu.brightnessOn);

        if (Config::menu.brightnessOn)
        {
            char brightText[16];
            snprintf(brightText, sizeof(brightText), "%.2f", Config::menu.brightness);
            if (UI::Slider("##brightness", "Brightness", &Config::menu.brightness, 0.05f, 3.0f, brightText))
            {
                Config::menu.brightness = std::round(Config::menu.brightness * 20.0f) / 20.0f;
                changed = true;
            }

            struct Look { const char* label; float value; };
            static constexpr Look looks[] = { { "Night##look_night", 0.15f }, { "Dusk##look_dusk", 0.45f }, { "Normal##look_normal", 1.0f },
                { "Bright##look_bright", 2.0f } };
            const float quarter = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 3.0f) / 4.0f);

            for (int i = 0; i < 4; ++i)
            {
                if (i)
                    ImGui::SameLine();

                const bool current = std::fabs(Config::menu.brightness - looks[i].value) < 0.01f;
                if (UI::Button(looks[i].label, ImVec2(i == 3 ? -1.0f : quarter, 0.0f), current ? UI::Kind::Primary : UI::Kind::Secondary))
                {
                    Config::menu.brightness = looks[i].value;
                    changed = true;
                }
            }
        }

        if (changed)
            MenuState::MarkDirty();

        UI::Hint("The map's own sky and light, changed on your screen only. A map without them stays as it is. Off: the map's values back.");
        UI::EndPanel();
    }

    // another map's sky, the map's fog thicker / closer / in a colour
    void RenderSkyFog()
    {
        if (!UI::BeginPanel("##world_skyfog", ImVec2(0.0f, 0.0f), "Sky & fog"))
        {
            UI::EndPanel();
            return;
        }

        bool changed = UI::Toggle("Another sky##sky_box_on", &Config::menu.skyBoxOn);

        if (Config::menu.skyBoxOn)
        {
            Config::menu.skyBox = std::clamp(Config::menu.skyBox, 0, World::SKY_COUNT - 1);
            ImGui::SetNextItemWidth(-FLT_MIN);

            if (ImGui::BeginCombo("##sky_box", tr(World::SKY_NAMES[Config::menu.skyBox])))
            {
                for (int i = 0; i < World::SKY_COUNT; ++i)
                {
                    char label[64];
                    snprintf(label, sizeof(label), "%s##sky_%d", tr(World::SKY_NAMES[i]), i);

                    if (ImGui::Selectable(label, Config::menu.skyBox == i) && Config::menu.skyBox != i)
                    {
                        Config::menu.skyBox = i;
                        changed = true;
                    }
                }

                ImGui::EndCombo();
            }
        }

        changed |= UI::Toggle("Fog##fog_on", &Config::menu.fogOn);

        if (Config::menu.fogOn)
        {
            float thickness = static_cast<float>(Config::menu.fogThickness);
            char text[16];
            snprintf(text, sizeof(text), "%d%%", Config::menu.fogThickness);

            if (UI::Slider("##fog_thickness", "Thickness", &thickness, 0.0f, 100.0f, text))
            {
                Config::menu.fogThickness = std::clamp(static_cast<int>(std::lround(thickness)), 0, 100);
                changed = true;
            }

            float distance = static_cast<float>(Config::menu.fogDistance);
            snprintf(text, sizeof(text), "%d%%", Config::menu.fogDistance);

            if (UI::Slider("##fog_distance", "How close", &distance, 0.0f, 100.0f, text))
            {
                Config::menu.fogDistance = std::clamp(static_cast<int>(std::lround(distance)), 0, 100);
                changed = true;
            }

            changed |= UI::Toggle("Fog colour##fog_colour_on", &Config::menu.fogColourOn);

            if (Config::menu.fogColourOn)
                changed |= RgbRow("##fog_colour", &Config::menu.fogColour);

            const int fogs = World::FogVolumes();

            if (fogs == 0)
                Warning("This map has no fog to change - try Weather -> Fog instead.");
        }

        if (changed)
            MenuState::MarkDirty();

        UI::Hint("Skies from CS2's own maps, on your screen only. Fog changes the map's own fog (a fog's colour: maps with a gradient fog; the others take the sky's colour).");
        UI::EndPanel();
    }

    // one click: sky, sky colour, world brightness, fog and weather together
    struct Theme
    {
        const char* label;
        int sky;                  // -1: the map's own
        int skyColour;            // -1: the map's own
        float skyBrightness;
        float brightness;         // world brightness, < 0: the map's own
        int fogThickness;         // < 0: the map's own fog
        int fogDistance;
        int fogColour;            // -1: no colour
        int weather;              // -1: none
        bool frost = false;       // CS2's frost on players + iced hands (Frost)
        bool wet = false;         // wet ground + wet players (Wet ground)
    };

    constexpr Theme THEMES[] = {
        { "Night##theme_night", World::SKY_RAINY_NIGHT, 0x3050A0, 0.7f, 0.55f, 30, 35, 0x1A2850, -1 },
        { "Synthwave##theme_synth", 18, 0xB03CFF, 1.2f, 0.7f, 45, 45, 0xFF3CC8, -1 },
        { "Winter##theme_winter", 12, -1, 1.0f, 1.1f, 55, 55, 0xDDE8FF, 0, true, false },
        { "Halloween##theme_halloween", 21, -1, 1.0f, 0.45f, 70, 65, 0xFF7A1A, 4 },
        { "Apocalypse##theme_apocalypse", 14, 0xFF3B1F, 1.0f, 0.6f, 65, 60, 0x8A2A10, 5 },
        { "Storm##theme_storm", World::SKY_RAINY_NIGHT, 0x5A6A80, 0.8f, 0.6f, 45, 40, 0x2A3442, World::WEATHER_STORM, false, true },
        { "Map's own##theme_reset", -1, -1, 1.0f, -1.0f, -1, 0, -1, -1 },
    };

    void ApplyTheme(const Theme& theme)
    {
        auto& m = Config::menu;
        m.skyBoxOn = theme.sky >= 0;
        if (theme.sky >= 0)
            m.skyBox = theme.sky;

        m.skyColourOn = theme.skyColour >= 0;
        if (theme.skyColour >= 0)
        {
            m.skyColour = theme.skyColour;
            m.skyBrightness = theme.skyBrightness;
        }

        m.brightnessOn = theme.brightness >= 0.0f;
        if (theme.brightness >= 0.0f)
            m.brightness = theme.brightness;

        m.fogOn = theme.fogThickness >= 0;
        if (theme.fogThickness >= 0)
        {
            m.fogThickness = theme.fogThickness;
            m.fogDistance = theme.fogDistance;
        }

        m.fogColourOn = theme.fogColour >= 0;
        if (theme.fogColour >= 0)
            m.fogColour = theme.fogColour;

        m.weatherOn = theme.weather >= 0;
        if (theme.weather >= 0)
            m.weatherType = theme.weather;

        // Winter: frost on players (CS2's own) and iced hands; Storm: soaked ground and players
        m.frostOn = theme.frost;
        if (theme.frost)
        {
            m.frostAmount = 0.0f;
            m.frostWho = 0;
            m.frostMelt = true;
            m.gloveLook = m.sleeveLook = Neon::HAND_LOOK_FROST;
        }
        else if (m.gloveLook == Neon::HAND_LOOK_FROST && m.sleeveLook == Neon::HAND_LOOK_FROST)
        {
            m.gloveLook = m.sleeveLook = 0;
        }

        m.wetOn = theme.wet;
        if (theme.wet)
        {
            m.wetness = 1.0f;
            m.wetRain = 1.0f;
            m.wetRipples = 0.8f;
            m.wetDrying = 0.0f;
            m.wetRoofs = false;
            m.wetPlayers = true;
        }

        MenuState::MarkDirty();
    }

    void RenderThemes()
    {
        if (!UI::BeginPanel("##world_themes", ImVec2(0.0f, 0.0f), "Presets"))
        {
            UI::EndPanel();
            return;
        }

        const float third = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f);

        constexpr int COUNT = static_cast<int>(std::size(THEMES));

        for (int i = 0; i < COUNT; ++i)
        {
            if (i % 3)
                ImGui::SameLine();

            const bool last = i == COUNT - 1;
            if (UI::Button(THEMES[i].label, ImVec2(i % 3 == 2 || last ? -1.0f : third, 0.0f), last ? UI::Kind::Ghost : UI::Kind::Secondary))
                ApplyTheme(THEMES[i]);
        }

        UI::Hint("Sets the sky, its colour, the world's brightness, the fog and the weather in one go - change any of them after. Winter adds frost and iced hands, Storm wet ground and wet players. Map's own: all of them off.");
        UI::EndPanel();
    }

    // your bullets as glowing beams, your hits' damage floating up
    void RenderTracers()
    {
        if (!UI::BeginPanel("##world_tracers", ImVec2(0.0f, 0.0f), "Bullet tracers"))
        {
            UI::EndPanel();
            return;
        }

        bool changed = UI::Toggle("My bullets glow##tracers_on", &Config::menu.tracersOn);

        if (Config::menu.tracersOn)
        {
            ImGui::BeginDisabled(Config::menu.tracerRainbow);
            changed |= RgbRow("##tracer_colour", &Config::menu.tracerColour);
            ImGui::EndDisabled();
            changed |= UI::Toggle("Rainbow##tracer_rainbow", &Config::menu.tracerRainbow);

            char text[16];
            snprintf(text, sizeof(text), "%.1f px", Config::menu.tracerWidth);
            if (UI::Slider("##tracer_width", "Width", &Config::menu.tracerWidth, 1.0f, 8.0f, text))
            {
                Config::menu.tracerWidth = std::round(Config::menu.tracerWidth * 2.0f) / 2.0f;
                changed = true;
            }

            snprintf(text, sizeof(text), "%.1f s", Config::menu.tracerSeconds);
            if (UI::Slider("##tracer_seconds", "How long", &Config::menu.tracerSeconds, 0.2f, 5.0f, text))
            {
                Config::menu.tracerSeconds = std::round(Config::menu.tracerSeconds * 10.0f) / 10.0f;
                changed = true;
            }

            changed |= UI::Toggle("Glow##tracer_glow", &Config::menu.tracerGlow);
            changed |= UI::Toggle("A dot where it hit##tracer_impacts", &Config::menu.tracerImpacts);
            changed |= UI::Toggle("From the gun (off: from my eyes)##tracer_gun", &Config::menu.tracerFromGun);
        }

        changed |= UI::Toggle("Damage numbers##damage_on", &Config::menu.damageNumbersOn);

        if (Config::menu.damageNumbersOn)
        {
            changed |= RgbRow("##damage_colour", &Config::menu.damageColour);

            char text[16];
            snprintf(text, sizeof(text), "%.1fx", Config::menu.damageSize);
            if (UI::Slider("##damage_size", "Size", &Config::menu.damageSize, 0.6f, 2.5f, text))
            {
                Config::menu.damageSize = std::round(Config::menu.damageSize * 10.0f) / 10.0f;
                changed = true;
            }

            changed |= UI::Toggle("Headshots in gold##damage_gold", &Config::menu.damageHeadshotGold);
        }

        if (changed)
            MenuState::MarkDirty();

        UI::Hint("Only your own bullets and the damage your hits did, where your bullet landed - nothing about other players. Only on your screen.");
        UI::EndPanel();
    }

    // fireworks around you when you win a round / are the MVP, the bodies' physics
    void RenderFun()
    {
        if (!UI::BeginPanel("##world_fun", ImVec2(0.0f, 0.0f), "Celebrations"))
        {
            UI::EndPanel();
            return;
        }

        bool changed = false;

        // a round effect: the list and a Test button (made around you)
        const auto roundEffect = [&](const char* id, int* effect)
        {
            const float test = S(70.0f);
            *effect = std::clamp(*effect, 0, CombatFx::ROUND_EFFECT_COUNT - 1);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - test - ImGui::GetStyle().ItemSpacing.x);

            if (ImGui::BeginCombo(id, tr(CombatFx::ROUND_EFFECT_NAMES[*effect])))
            {
                for (int i = 0; i < CombatFx::ROUND_EFFECT_COUNT; ++i)
                {
                    char label[64];
                    snprintf(label, sizeof(label), "%s##%s_%d", tr(CombatFx::ROUND_EFFECT_NAMES[i]), id, i);

                    if (ImGui::Selectable(label, *effect == i) && *effect != i)
                    {
                        *effect = i;
                        changed = true;
                    }
                }

                ImGui::EndCombo();
            }

            ImGui::SameLine();
            char testId[48];
            snprintf(testId, sizeof(testId), "Test%s_test", id);

            if (UI::Button(testId, ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
                CombatFx::TestRound(*effect);
        };

        changed |= UI::Toggle("When my team wins a round##celebrate_win", &Config::menu.celebrateRoundWin, World::ParticlesAvailable());
        changed |= UI::Toggle("When I'm the MVP##celebrate_mvp", &Config::menu.celebrateMvp, World::ParticlesAvailable());

        if (Config::menu.celebrateRoundWin || Config::menu.celebrateMvp)
            roundEffect("##celebrate_effect", &Config::menu.celebrateEffect);

        changed |= UI::Toggle("When my team loses a round##celebrate_loss", &Config::menu.celebrateRoundLoss, World::ParticlesAvailable());

        if (Config::menu.celebrateRoundLoss)
            roundEffect("##celebrate_lose_effect", &Config::menu.celebrateLoseEffect);

        if (changed)
            MenuState::MarkDirty();

        UI::Hint("CS2's own effects (its pet photo booth's) around you - Test shows one in a match.");
        UI::EndPanel();
    }

    // the bodies that fall after a kill: CS2's ragdolls, only on your screen
    void RenderRagdolls()
    {
        if (!UI::BeginPanel("##world_ragdolls", ImVec2(0.0f, 0.0f), "Ragdolls"))
        {
            UI::EndPanel();
            return;
        }

        bool changed = UI::Toggle("Ragdoll physics##ragdoll_on", &Config::menu.ragdollOn);

        if (Config::menu.ragdollOn)
        {
            const float fifth = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f);

            for (int i = 0; i < CombatFx::RAGDOLL_COUNT; ++i)
            {
                if (i % 3)
                    ImGui::SameLine();

                char label[48];
                snprintf(label, sizeof(label), "%s##ragdoll_%d", tr(CombatFx::RAGDOLL_NAMES[i]), i);
                const bool current = Config::menu.ragdollMode == i;

                if (UI::Button(label, ImVec2(i % 3 == 2 ? -1.0f : fifth, 0.0f), current ? UI::Kind::Primary : UI::Kind::Secondary))
                {
                    Config::menu.ragdollMode = i;
                    changed = true;
                }
            }

            if (Config::menu.ragdollMode == 4)
            {
                char text[16];
                snprintf(text, sizeof(text), "%.2fx", Config::menu.ragdollGravity);
                if (UI::Slider("##ragdoll_gravity", "Gravity", &Config::menu.ragdollGravity, -2.0f, 5.0f, text))
                {
                    Config::menu.ragdollGravity = std::round(Config::menu.ragdollGravity * 20.0f) / 20.0f;
                    changed = true;
                }

                snprintf(text, sizeof(text), "%.1fx", Config::menu.ragdollPush);
                if (UI::Slider("##ragdoll_push", "How hard hits push", &Config::menu.ragdollPush, 0.0f, 20.0f, text))
                {
                    Config::menu.ragdollPush = std::round(Config::menu.ragdollPush * 2.0f) / 2.0f;
                    changed = true;
                }
            }

            if (!CombatFx::RagdollsAvailable())
                Warning("Couldn't find CS2's ragdoll settings - a CS2 update changed them.");
        }

        if (changed)
            MenuState::MarkDirty();

        UI::Hint("The bodies that fall after a kill - CS2's ragdolls, only on your screen.");
        UI::EndPanel();
    }

    // a sound: the list, and a play button to hear it
    bool SoundRow(const char* id, int* sound, bool kill, bool enabled)
    {
        bool changed = false;
        const float play = ImGui::GetFrameHeight();
        *sound = std::clamp(*sound, 0, Effects::SOUND_COUNT - 1);

        ImGui::BeginDisabled(!enabled);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - play - ImGui::GetStyle().ItemSpacing.x);

        if (ImGui::BeginCombo(id, tr(Effects::SOUND_NAMES[*sound])))
        {
            for (int i = 0; i < Effects::SOUND_COUNT; ++i)
            {
                if (ImGui::Selectable(tr(Effects::SOUND_NAMES[i]), *sound == i) && *sound != i)
                {
                    *sound = i;
                    changed = true;
                }
            }

            ImGui::EndCombo();
        }

        ImGui::SameLine();
        char playId[48];
        snprintf(playId, sizeof(playId), "%s_play", id);

        if (UI::IconButton(playId, 0xE037 /* play_arrow */, play, "Play it"))
            Effects::Preview(*sound, kill);

        ImGui::EndDisabled();
        return changed;
    }

    // a sound when you hit / kill, an effect on the body you killed
    void RenderHitKill()
    {
        if (!UI::BeginPanel("##world_hitkill", ImVec2(0.0f, 0.0f), "Hit & kill"))
        {
            UI::EndPanel();
            return;
        }

        bool changed = false;
        changed |= UI::Toggle("Sound when I hit##hit_on", &Config::menu.hitSoundOn);
        changed |= SoundRow("##hit_sound", &Config::menu.hitSound, false, Config::menu.hitSoundOn);
        changed |= UI::Toggle("Sound when I kill##kill_on", &Config::menu.killSoundOn);
        changed |= SoundRow("##kill_sound", &Config::menu.killSound, true, Config::menu.killSoundOn);

        float volume = static_cast<float>(Config::menu.effectVolume);
        char volumeText[16];
        snprintf(volumeText, sizeof(volumeText), "%d%%", Config::menu.effectVolume);

        if (UI::Slider("##effect_volume", "Volume (Lootline's sounds)", &volume, 0.0f, 100.0f, volumeText))
        {
            Config::menu.effectVolume = std::clamp(static_cast<int>(std::lround(volume)), 0, 100);
            changed = true;
        }

        changed |= UI::Toggle("Effect when I kill##kill_effect_on", &Config::menu.killEffectOn, World::ParticlesAvailable());

        if (Config::menu.killEffectOn)
        {
            const float test = ImGui::CalcTextSize(tr("Test")).x + ImGui::GetStyle().FramePadding.x * 4.0f;
            Config::menu.killEffect = std::clamp(Config::menu.killEffect, 0, Effects::EFFECT_COUNT - 1);
            ImGui::BeginDisabled(Config::menu.killEffectRandom);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - test - ImGui::GetStyle().ItemSpacing.x);

            if (ImGui::BeginCombo("##kill_effect", Config::menu.killEffectRandom ? tr("Random") : tr(Effects::EFFECT_NAMES[Config::menu.killEffect])))
            {
                for (int i = 0; i < Effects::EFFECT_COUNT; ++i)
                {
                    if (ImGui::Selectable(tr(Effects::EFFECT_NAMES[i]), Config::menu.killEffect == i) && Config::menu.killEffect != i)
                    {
                        Config::menu.killEffect = i;
                        changed = true;
                    }
                }

                ImGui::EndCombo();
            }
            ImGui::EndDisabled();

            ImGui::SameLine();
            if (UI::Button("Test##kill_effect_test", ImVec2(test, 0.0f), UI::Kind::Secondary))
                Effects::TestEffect(Config::menu.killEffect);

            changed |= UI::Toggle("A random one each kill##kill_effect_random", &Config::menu.killEffectRandom);
        }

        changed |= UI::Toggle("Only for headshots##kill_headshot_only", &Config::menu.killHeadshotOnly);

        if (changed)
            MenuState::MarkDirty();

        UI::Hint("Only you hear and see these. Test shows the effect in front of you (in a match). Your own sounds: hit.wav / kill.wav in the data folder (Settings -> Open data folder), then \"My own .wav\".");

        // the finer ones: pitch, streaks, a headshot sound, where and how long the kill effect stays
        static bool more = false;
        if (MoreSettings("hitkill_more", &more))
        {
            Tune("##adv_hit_pitch", "Hit sound pitch", &Config::menu.hitPitch, 0.5f, 2.0f, 0.05f, "%.2fx");
            Tune("##adv_kill_pitch", "Kill sound pitch", &Config::menu.killPitch, 0.5f, 2.0f, 0.05f, "%.2fx");

            if (UI::Toggle("Kill streak: each kill a little higher##adv_streak", &Config::menu.killStreakPitch))
                MenuState::MarkDirty();

            if (UI::Toggle("Another sound for headshots##adv_headshot", &Config::menu.headshotSoundOn))
                MenuState::MarkDirty();

            if (Config::menu.headshotSoundOn && SoundRow("##adv_headshot_sound", &Config::menu.headshotSound, false, true))
                MenuState::MarkDirty();

            Tune("##adv_effect_height", "Kill effect: height on the body", &Config::menu.killEffectHeight, 0.0f, 90.0f, 1.0f, "%.0f");
            Tune("##adv_effect_seconds", "Kill effect: removed after", &Config::menu.killEffectSeconds, 1.0f, 12.0f, 0.5f, "%.1f s");
            UI::Hint("Pitch: Lootline's own sounds and your .wav (CS2's sounds play as they are). A streak: kills less than 5 s apart.");
        }

        UI::EndPanel();
    }

    // A colour picker row for a 0xRRGGBB config value. True = changed.
    bool RgbRow(const char* id, int* rgb)
    {
        float c[3] = { static_cast<float>((*rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((*rgb >> 8) & 0xFF) / 255.0f,
            static_cast<float>(*rgb & 0xFF) / 255.0f };
        ImGui::SetNextItemWidth(-FLT_MIN);

        if (!ImGui::ColorEdit3(id, c, ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_InputRGB | ImGuiColorEditFlags_Uint8))
            return false;

        const auto channel = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        *rgb = (channel(c[0]) << 16) | (channel(c[1]) << 8) | channel(c[2]);
        return true;
    }

    // over your screen: a colour washing in when you kill, the flashbang in black
    void RenderScreen()
    {
        if (!UI::BeginPanel("##world_screen", ImVec2(0.0f, 0.0f), "Screen"))
        {
            UI::EndPanel();
            return;
        }

        bool changed = UI::Toggle("Kill flash##kill_flash_on", &Config::menu.killFlashOn);

        if (Config::menu.killFlashOn)
        {
            changed |= RgbRow("##kill_flash_colour", &Config::menu.killFlashColour);

            static constexpr const char* styles[] = { "Edges##kf_style", "Whole screen##kf_style" };
            changed |= UI::Segmented("##kill_flash_style", styles, &Config::menu.killFlashStyle);

            float strength = static_cast<float>(Config::menu.killFlashStrength);
            char text[16];
            snprintf(text, sizeof(text), "%d%%", Config::menu.killFlashStrength);
            if (UI::Slider("##kill_flash_strength", "Strength", &strength, 5.0f, 100.0f, text))
            {
                Config::menu.killFlashStrength = std::clamp(static_cast<int>(std::lround(strength)), 5, 100);
                changed = true;
            }

            snprintf(text, sizeof(text), "%.2f s", Config::menu.killFlashSeconds);
            if (UI::Slider("##kill_flash_seconds", "How long", &Config::menu.killFlashSeconds, 0.15f, 3.0f, text))
            {
                Config::menu.killFlashSeconds = std::round(Config::menu.killFlashSeconds * 20.0f) / 20.0f;
                changed = true;
            }

            if (UI::Button("Test##kill_flash_test", ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
                Effects::TestKillFlash();
        }

        changed |= UI::Toggle("Black flashbang##black_flash", &Config::menu.blackFlash);

        if (changed)
            MenuState::MarkDirty();

        UI::Hint("Kill flash: your screen washes in the colour for a moment when you kill. Black flashbang: a flash blinds you just as long, in black instead of white - easier on the eyes at night.");
        UI::EndPanel();
    }

    // smoke grenades in your colour (each one, anyone's - only on your screen)
    void RenderSmoke()
    {
        if (!UI::BeginPanel("##world_smoke", ImVec2(0.0f, 0.0f), "Smoke"))
        {
            UI::EndPanel();
            return;
        }

        bool changed = UI::Toggle("Smoke colour##smoke_on", &Config::menu.smokeColourOn);

        if (Config::menu.smokeColourOn)
        {
            ImGui::BeginDisabled(Config::menu.smokeRandom);
            changed |= RgbRow("##smoke_colour", &Config::menu.smokeColour);
            ImGui::EndDisabled();
            changed |= UI::Toggle("Each smoke its own colour##smoke_random", &Config::menu.smokeRandom);
        }

        if (changed)
            MenuState::MarkDirty();

        UI::Hint("Smokes thrown after this get the colour (a smoke takes it when it pops). Only on your screen.");
        UI::EndPanel();
    }

    // your charms with CS2's glow outline: a colour, how bright, rainbow / pulse
    // World -> Hands: one part's look (its own / a colour / neon), its colour and rainbow. True = changed.
    bool HandPartRows(const char* id, int* look, int* colour, bool* rainbow)
    {
        char segment[4][48];
        snprintf(segment[0], sizeof(segment[0]), "%s##%s", tr("Their own"), id);
        snprintf(segment[1], sizeof(segment[1]), "%s##%s", tr("Colour"), id);
        snprintf(segment[2], sizeof(segment[2]), "%s##%s", tr("Neon"), id);
        snprintf(segment[3], sizeof(segment[3]), "%s##%s", tr("Frost"), id);
        const char* segments[] = { segment[0], segment[1], segment[2], segment[3] };
        char segmentedId[64];
        snprintf(segmentedId, sizeof(segmentedId), "##%s_look", id);
        bool changed = UI::Segmented(segmentedId, segments, look);

        if (*look == 1 || *look == 2)
        {
            char colourId[64], rainbowId[64];
            snprintf(colourId, sizeof(colourId), "##%s_colour", id);
            snprintf(rainbowId, sizeof(rainbowId), "%s##%s_rainbow", tr("Rainbow"), id);

            ImGui::BeginDisabled(*rainbow);
            changed |= RgbRow(colourId, colour);
            ImGui::EndDisabled();
            changed |= UI::Toggle(rainbowId, rainbow);
        }

        return changed;
    }

    void RenderHands()
    {
        if (!UI::BeginPanel("##world_hands", ImVec2(0.0f, 0.0f), "Hands"))
        {
            UI::EndPanel();
            return;
        }

        UI::SectionTitle("Gloves");
        bool changed = HandPartRows("hand_glove", &Config::menu.gloveLook, &Config::menu.gloveColour, &Config::menu.gloveRainbow);
        UI::SectionTitle("Sleeves");
        changed |= HandPartRows("hand_sleeve", &Config::menu.sleeveLook, &Config::menu.sleeveColour, &Config::menu.sleeveRainbow);

        if (changed)
            MenuState::MarkDirty();

        UI::Hint("Your hands in first person, only on your screen. Colour tints them (dark gloves change less), Neon makes them glow in the colour like the neon charms. The skin of bare hands stays as it is.");

        // gloves gone? another player model for a frame makes the game rebuild them (was Misc -> Gloves)
        if (UI::Button("Refresh gloves##refresh_gloves", ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
            SkinChanger::RefreshPlayerModel();

        UI::Hint("Gloves gone? This brings them back. After you sell a defuse kit it happens by itself.");
        UI::EndPanel();
    }

}

namespace
{
    struct ModelFile
    {
        std::string path;     // "characters/models/x/y.vmdl" (what SetModel takes)
        std::string name;     // "y"
        std::string folder;   // "x"
        std::string search;   // lowercase path
        int verdict = -1;     // ModelCheck's (Verdict), -1 = not checked yet (a few per frame)
    };

    std::vector<ModelFile> g_models;
    bool g_modelsScanned = false;
    std::string g_modelSearch;
    std::string g_pickedModel;           // the list's pick ("characters/models/x/y.vmdl"); the toggle on = worn too
    int g_addSide = 0;                   // Add to inventory: 0 T, 1 CT
    std::uint16_t g_addPicture[2] = {};  // ... the agent it comes as (its picture in CS2's inventory), per side
    std::string g_addedText;             // "... is in your inventory" for a moment
    bool g_addedOk = true;               // ... with its own picture
    double g_addedAt = -100.0;
    bool g_previewActive = false;        // the World tab asked for the 3D preview (closed when the tab goes)

    // Every agent of a side with a model (not the maps' default ones), by name - what a custom model item can come as.
    const std::vector<const ItemDefinitionInfo*>& SideAgents(int side)
    {
        static std::vector<const ItemDefinitionInfo*> lists[2];   // render thread
        std::vector<const ItemDefinitionInfo*>& list = lists[side == 1 ? 1 : 0];

        if (list.empty())
        {
            for (const ItemDefinitionInfo& item : Skins::g_ItemSchema.GetItems())
                if (item.isAgent && item.hasUsableAgentModel && (side == 1 ? item.isCounterTerroristAgent : item.isTerroristAgent) &&
                    item.baseName.find("_map_based") == std::string::npos)
                    list.push_back(&item);

            std::sort(list.begin(), list.end(), [](const ItemDefinitionInfo* a, const ItemDefinitionInfo* b) { return a->displayName < b->displayName; });
        }

        return list;
    }

    // The 3D view's place when the picked model can crash CS2 (ModelCheck: made for an older CS2, cut off, files
    // missing) or isn't a body: what's wrong with it, and a button ("Load it anyway"). The preview never gets it then.
    // True = the button was clicked.
    int RenderModelProblem(const ModelCheck::Result& check, float width, const char* button)
    {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const float pad = S(16.0f);
        const float inner = std::max(width - 2.0f * pad, S(80.0f));

        draw->ChannelsSplit(2);
        draw->ChannelsSetCurrent(1);   // the text over the box (drawn once its height is known)

        ImGui::SetCursorScreenPos(ImVec2(min.x + pad, min.y + pad));
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner);

        ImGui::PushFont(UI::FontSemibold);
        ImGui::PushStyleColor(ImGuiCol_Text, UI::Col::Danger);
        ImGui::TextUnformatted(tr(ModelCheck::Title(check.verdict)));
        ImGui::PopStyleColor();
        ImGui::PopFont();

        ImGui::TextUnformatted(tr(ModelCheck::Explain(check.verdict)));

        if (!check.detail.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text, UI::Col::TextDim);
            ImGui::TextUnformatted(check.detail.c_str());   // file names: as they are
            ImGui::PopStyleColor();
        }

        ImGui::PushStyleColor(ImGuiCol_Text, UI::Col::TextDim);
        ImGui::TextUnformatted(tr(check.verdict == ModelCheck::Verdict::Outdated
            ? "Get a version made for today's CS2 (with .vnmgraph / .vnmskel files) - the 3D preview, the inspect and a match stay safe meanwhile: it isn't loaded."
            : "The 3D preview, the inspect and a match stay safe: it isn't loaded."));
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();

        UI::Gap(6.0f);
        int clicked = UI::Button(button, ImVec2(inner, 0.0f), UI::Kind::Danger) ? 1 : 0;
        // you know better (it works for you): marked approved, kept, purple in the lists
        if (UI::Button("Model is OK - mark it approved##pm_approve", ImVec2(inner, 0.0f), UI::Kind::Secondary))
            clicked = 2;
        ImGui::EndGroup();

        const ImVec2 max(min.x + width, ImGui::GetItemRectMax().y + pad);
        draw->ChannelsSetCurrent(0);
        draw->AddRectFilled(min, max, UI::Col::Raised, S(10.0f));
        draw->AddRect(min, max, UI::WithAlpha(UI::Col::Danger, 0.6f), S(10.0f), 0, S(1.5f));
        draw->ChannelsMerge();

        ImGui::SetCursorScreenPos(ImVec2(min.x, max.y + ImGui::GetStyle().ItemSpacing.y));
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
        return clicked;
    }

    // World -> Player model -> Add to inventory: the picked model as one of your Lootline agents - CS2's inventory
    // lists it under the model's name (with the picture of the agent it comes as), you equip it on that side like any
    // agent, and in a match you wear the model (SyncLoadout -> the skin changer's agentModel).
    void RenderAddModelToInventory(const ModelFile& file)
    {

        static constexpr const char* sides[] = { "T side##pm_side", "CT side##pm_side" };
        UI::Segmented("##pm_add_side", sides, &g_addSide);

        const std::vector<const ItemDefinitionInfo*>& agents = SideAgents(g_addSide);
        std::uint16_t& picture = g_addPicture[g_addSide == 1 ? 1 : 0];

        if (!agents.empty() && std::none_of(agents.begin(), agents.end(), [&](const ItemDefinitionInfo* a) { return a->definitionIndex == picture; }))
            picture = agents.front()->definitionIndex;

        const ItemDefinitionInfo* chosen = Skins::g_ItemSchema.GetItem(picture);

        // a model that can crash CS2 isn't loaded at all (not even here): what's wrong with it instead
        const ModelCheck::Result check = ModelCheck::Check(file.path);
        const bool loads = ModelCheck::Loads(check.verdict);
        const bool blocked = !loads && !ModelCheck::Allowed(file.path) && !ModelCheck::Approved(file.path);
        const float width = ImGui::GetContentRegionAvail().x;
        const float height = std::floor(std::min(width, S(520.0f)));
        bool previewShown = false;

        const bool approved = ModelCheck::Approved(file.path);

        if (blocked)
        {
            const int clicked = RenderModelProblem(check, width, "Load it anyway (it may crash CS2)##pm_anyway");
            if (clicked == 1)
                ModelCheck::Allow(file.path);
            else if (clicked == 2)
                SetModelApproved(file.path, true);
        }
        else if (!Config::menu.preview3d)
        {
            UI::Note("The 3D preview is off - turn it on to see the model (and to take its picture for your inventory).");
        }
        else
        {
            // the model itself in CS2's preview - its picture in the inventory is taken from it when it's added
            ModelPreview::Request request = ModelPreview::MakeAgentRequest(picture);
            request.modelPath = file.path;
            request.counterTerrorist = g_addSide == 1;
            ModelPreviewWidget::UpdateRequest(request);   // every frame, like the Inventory tab's (the same request: kept as it is)
            g_previewActive = true;
            previewShown = ModelPreview::GetFrame().valid && ModelPreview::DisplayedRevision() == ModelPreview::LatestRevision();

            if (ModelPreview::GetFrame().valid)
            {
                // a square box in the middle of the column (the frame is wider than tall: only its sides are cut)
                const float side = std::min(width, height);
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::floor((width - side) * 0.5f));
                const ImVec2 min = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddRectFilled(min, ImVec2(min.x + side, min.y + side), UI::Col::Raised, S(10.0f));
                ModelPreviewWidget::Render(request, side, side);
            }
            else
            {
                UI::Note(ModelPreview::GetStatusText());
            }

            if (!loads && !approved)
            {
                char line[400];
                snprintf(line, sizeof(line), "%s - %s", tr(ModelCheck::Title(check.verdict)), tr("loaded anyway, it may crash CS2."));
                Warning(line);
            }
            else if (check.verdict == ModelCheck::Verdict::MissingParts && !approved)
            {
                char line[600];
                snprintf(line, sizeof(line), "%s: %s", tr(ModelCheck::Explain(check.verdict)), check.detail.c_str());
                UI::Note(line);
            }
        }

        // approved by you / can be: "Model is OK"
        if (approved)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, APPROVED_COLOUR);
            ImGui::TextUnformatted(tr("Approved - you marked this model OK."));
            ImGui::PopStyleColor();

            if (UI::Button("Take the approval back##pm_unapprove", ImVec2(-1.0f, 0.0f), UI::Kind::Ghost))
                SetModelApproved(file.path, false);
        }
        else if (!blocked && check.verdict != ModelCheck::Verdict::Ok && UI::Button("Model is OK - mark it approved##pm_approve2", ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
        {
            SetModelApproved(file.path, true);
        }

        if (UI::Toggle("3D preview##pm_3d", &Config::menu.preview3d))
            MenuState::MarkDirty();

        if (!blocked && Config::menu.preview3d)
        {
            if (UI::Toggle("Spin it##pm_spin", &Config::menu.previewSpin))
                MenuState::MarkDirty();

            // the picture's background: see-through (CS2's own card behind it) or a colour of yours
            if (UI::Toggle("Picture on a colour (else see-through)##pm_bg", &Config::menu.pictureBackgroundOn))
                MenuState::MarkDirty();

            if (Config::menu.pictureBackgroundOn && RgbRow("##pm_bg_colour", &Config::menu.pictureBackground))
                MenuState::MarkDirty();
        }

        ImGui::TextUnformatted(tr("The agent it comes as (CS2's inspect and menus show it)"));
        ImGui::SetNextItemWidth(-1.0f);

        if (ImGui::BeginCombo("##pm_add_picture", chosen ? chosen->displayName.c_str() : "-"))
        {
            for (const ItemDefinitionInfo* agent : agents)
            {
                char label[200];
                snprintf(label, sizeof(label), "%s##pm_pic_%u", agent->displayName.c_str(), static_cast<unsigned>(agent->definitionIndex));

                if (ImGui::Selectable(label, agent->definitionIndex == picture))
                    picture = agent->definitionIndex;
            }

            ImGui::EndCombo();
        }

        char button[200];
        const int written = snprintf(button, sizeof(button), tr("Add \"%s\" to your inventory"), file.name.c_str());
        if (written > 0 && written < static_cast<int>(sizeof(button)) - 9)
            std::strcat(button, "##pm_add");

        if (UI::Button(button, ImVec2(-1.0f, 0.0f), UI::Kind::Primary, chosen != nullptr && !blocked))
        {
            Unboxer::Item item;
            item.kind = Unboxer::Kind::Drop;
            item.definition = picture;
            item.quality = 4;
            const int tier = Cases::ItemTier(picture);
            item.rarity = Cases::Rarity(static_cast<Cases::Tier>(tier >= 0 ? tier : static_cast<int>(Cases::TierMilSpec)));
            item.customName = file.name;   // CS2 lists it under the model's name
            item.model = file.path;

            // its own picture: the preview as it is now (only once it shows this model)
            std::vector<std::uint32_t> pixels;
            std::uint32_t frameWidth = 0, frameHeight = 0;
            std::string error;
            bool pictured = false;

            if (previewShown && ModelPreview::ReadFrame(pixels, frameWidth, frameHeight) && pixels.size() >= static_cast<std::size_t>(frameWidth) * frameHeight)
            {
                // on your colour (pixels 0xAABBGGRR, the colour 0xRRGGBB): the model over it, every pixel opaque
                if (Config::menu.pictureBackgroundOn)
                {
                    const std::uint32_t bg = static_cast<std::uint32_t>(Config::menu.pictureBackground);
                    const std::uint32_t bgR = (bg >> 16) & 0xFF, bgG = (bg >> 8) & 0xFF, bgB = bg & 0xFF;

                    for (std::uint32_t& pixel : pixels)
                    {
                        const std::uint32_t a = pixel >> 24;
                        const auto mix = [a](std::uint32_t over, std::uint32_t under) { return (over * a + under * (255 - a) + 127) / 255; };
                        pixel = 0xFF000000u | (mix((pixel >> 16) & 0xFF, bgB) << 16) | (mix((pixel >> 8) & 0xFF, bgG) << 8) | mix(pixel & 0xFF, bgR);
                    }
                }

                std::string name;
                for (const char c : file.name)
                    name += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : '_';

                char suffix[24];
                snprintf(suffix, sizeof(suffix), "_%llx", static_cast<unsigned long long>(GetTickCount64()));
                const std::string image = "econ/characters/lootline/" + name.substr(0, 48) + suffix;   // a new name: CS2 keeps pictures it loaded

                if (SkinImages::SavePanoramaPicture(pixels.data(), frameWidth, frameHeight, image, error))
                {
                    item.picture = image;
                    pictured = true;
                }
            }
            else
            {
                error = "the 3D preview wasn't showing it yet";
            }

            Unboxer::AddItem(item, 1);

            char done[320];
            snprintf(done, sizeof(done), tr("\"%s\" is in your inventory - equip it on the %s side in CS2's inventory."),
                file.name.c_str(), g_addSide == 1 ? "CT" : "T");
            g_addedText = done;

            if (!pictured)
                g_addedText += std::string(" ") + tr("(Its picture is the agent's:") + " " + error + ")";

            g_addedOk = pictured;
            g_addedAt = ImGui::GetTime();
        }

        if (ImGui::GetTime() - g_addedAt < 8.0 && !g_addedText.empty())
            UI::Status(g_addedOk, g_addedText.c_str());

        UI::Note("It comes as an agent named after the model, with a picture of the model as the preview shows it (turn it first if you like). Equip it in CS2's inventory like any agent - in a match you wear the model, and CS2's New Item window, inspect and menus show it too (not for a red model: those show the agent it comes as).");
    }

    // the game's csgo folder: client.dll is in csgo\bin\win64
    std::filesystem::path CsgoFolder()
    {
        wchar_t path[MAX_PATH] = {};
        const HMODULE client = GetModuleHandleW(L"client.dll");

        if (!client || !GetModuleFileNameW(client, path, MAX_PATH))
            return {};

        return std::filesystem::path(path).parent_path().parent_path().parent_path();
    }

    std::filesystem::path ModelsFolder()
    {
        const std::filesystem::path csgo = CsgoFolder();
        return csgo.empty() ? csgo : csgo / "characters" / "models";
    }

    // every .vmdl_c under csgo\characters\models (models people add; the game's own are packed, not files)
    void ScanModels()
    {
        g_modelsScanned = true;
        g_models.clear();

        const std::filesystem::path csgo = CsgoFolder();
        const std::filesystem::path folder = ModelsFolder();
        std::error_code ec;

        if (csgo.empty() || !std::filesystem::is_directory(folder, ec))
            return;

        for (auto it = std::filesystem::recursive_directory_iterator(folder, ec); !ec && it != std::filesystem::recursive_directory_iterator() &&
            g_models.size() < 500; it.increment(ec))
        {
            if (!it->is_regular_file(ec) || it->path().extension() != ".vmdl_c")
                continue;

            const std::u8string relative8 = std::filesystem::relative(it->path(), csgo, ec).generic_u8string();
            std::string relative(reinterpret_cast<const char*>(relative8.c_str()), relative8.size());
            if (ec || relative.size() < 2)
                continue;

            relative.pop_back();   // "....vmdl_c" -> "....vmdl"
            relative.pop_back();

            ModelFile file;
            file.path = relative;
            file.name = reinterpret_cast<const char*>(it->path().stem().u8string().c_str());
            file.folder = reinterpret_cast<const char*>(it->path().parent_path().filename().u8string().c_str());
            file.search = relative;
            for (char& c : file.search)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            g_models.push_back(std::move(file));
        }

        std::sort(g_models.begin(), g_models.end(), [](const ModelFile& a, const ModelFile& b) { return a.search < b.search; });
    }

    // ── World -> Player model -> From your Workshop downloads ──
    std::string g_pickedWorkshop;                         // a Workshop model picked (not in the game folder yet)
    std::unordered_map<std::string, int> g_workshopVerdicts;   // its check (ModelCheck::Verdict), a few per frame
    bool g_copyWasBusy = false;

    void RenderWorkshopModels(const std::string& search)
    {
        UI::SectionTitle("From your Workshop downloads");

        if (WorkshopModels::Folder().empty())
        {
            UI::Note("No Steam Workshop folder for CS2 found next to the game.");
            return;
        }

        const std::vector<WorkshopModels::Model>& all = WorkshopModels::List();

        // the player models that aren't in the game folder yet (copied ones are in the list above)
        std::unordered_set<std::string> inGame;
        for (const ModelFile& file : g_models)
            inGame.insert(file.search);

        std::vector<const WorkshopModels::Model*> models;
        for (const WorkshopModels::Model& model : all)
            if (model.target == ModelCheck::Target::Player && !inGame.count(model.path))
                models.push_back(&model);

        char status[200];
        snprintf(status, sizeof(status), tr("%d Workshop downloads, %d player models in them not in the game folder yet%s"),
            WorkshopModels::Downloads(), static_cast<int>(models.size()), WorkshopModels::Scanning() ? tr(" - still reading them...") : "");
        UI::Note(status);

        if (UI::Button("Look in the Workshop downloads again##pm_ws_rescan", ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
        {
            WorkshopModels::Rescan();
            g_workshopVerdicts.clear();
        }

        if (models.empty())
        {
            if (!WorkshopModels::Scanning())
                UI::Note("Subscribe to a player model pack - or a map with its own characters - on CS2's Steam Workshop: Steam downloads it, and its models show up here.");
            return;
        }

        int checks = 0;
        for (const WorkshopModels::Model* model : models)
        {
            if (g_workshopVerdicts.count(model->path))
                continue;
            if (++checks > 3)
                break;
            g_workshopVerdicts[model->path] = static_cast<int>(WorkshopModels::Check(*model).verdict);
        }

        const WorkshopModels::Model* picked = nullptr;

        std::vector<const WorkshopModels::Model*> shown;
        for (const WorkshopModels::Model* model : models)
        {
            if (model->path == g_pickedWorkshop)
                picked = model;

            if (search.empty() || model->path.find(search) != std::string::npos || model->title.find(search) != std::string::npos)
                shown.push_back(model);
        }

        if (ImGui::BeginChild("##pm_ws_list", ImVec2(0.0f, S(170.0f)), ImGuiChildFlags_None, ImGuiWindowFlags_None))
        {
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(shown.size()));

            while (clipper.Step())
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
            {
                const WorkshopModels::Model* model = shown[static_cast<std::size_t>(row)];
                const auto known = g_workshopVerdicts.find(model->path);
                const int verdictNumber = known != g_workshopVerdicts.end() ? known->second : -1;
                const auto verdict = static_cast<ModelCheck::Verdict>(verdictNumber);
                const bool approvedModel = ModelCheck::Approved(model->path);
                const bool bad = verdictNumber >= 0 && !ModelCheck::Loads(verdict) && !approvedModel;
                const std::string from = model->title.empty() ? "Workshop " + model->item : model->title.substr(0, 40);
                char label[480];

                if (verdictNumber > 0 || approvedModel)
                    snprintf(label, sizeof(label), "%s   (%s)   - %s##ws_%s", model->name.c_str(), from.c_str(),
                        approvedModel ? tr("approved") : tr(ModelCheck::Tag(verdict)), model->path.c_str());
                else
                    snprintf(label, sizeof(label), "%s   (%s)##ws_%s", model->name.c_str(), from.c_str(), model->path.c_str());

                ImGui::PushStyleColor(ImGuiCol_Text, approvedModel ? APPROVED_COLOUR : bad ? UI::Col::Danger : verdict == ModelCheck::Verdict::MissingParts ? UI::Col::Warning
                    : verdictNumber < 0 ? UI::Col::TextDim : UI::Col::Text);

                if (ImGui::Selectable(label, model->path == g_pickedWorkshop))
                {
                    g_pickedWorkshop = model->path;
                    picked = model;
                }

                ImGui::PopStyleColor();
            }
        }
        ImGui::EndChild();

        // the copy: going, or just finished
        const WorkshopModels::Progress progress = WorkshopModels::GetProgress();

        if (progress.busy)
        {
            char line[300];
            snprintf(line, sizeof(line), tr("Copying %s... %d files (%.1f MB)"), progress.path.c_str(), progress.files,
                static_cast<double>(progress.bytes) / (1024.0 * 1024.0));
            UI::Note(line);
        }
        else if (g_copyWasBusy && progress.done)
        {
            ScanModels();   // it's a file in the game folder now: the list above has it

            if (progress.ok)
            {
                g_pickedModel = progress.path;
                g_pickedWorkshop.clear();
                picked = nullptr;
            }
        }

        g_copyWasBusy = progress.busy;

        if (progress.done && !progress.busy)
        {
            char line[400];
            if (progress.ok)
                snprintf(line, sizeof(line), tr("Copied %s (%d files, %.1f MB) - it's picked in the list above. If CS2 shows it as ERROR, restart CS2 once."),
                    progress.path.c_str(), progress.files, static_cast<double>(progress.bytes) / (1024.0 * 1024.0));
            else
                snprintf(line, sizeof(line), "%s: %s", tr("Not copied"), progress.error.c_str());
            UI::Status(progress.ok, line);
        }

        if (!picked)
            return;

        const ModelCheck::Result check = WorkshopModels::Check(*picked);
        const float width = ImGui::GetContentRegionAvail().x;

        if (!ModelCheck::Loads(check.verdict) && !ModelCheck::Approved(picked->path))
        {
            const int clicked = RenderModelProblem(check, width, "Copy it anyway (it may crash CS2)##pm_ws_anyway");
            if (clicked == 1 && WorkshopModels::StartCopy(*picked))
                ModelCheck::Allow(picked->path);
            else if (clicked == 2)
                SetModelApproved(picked->path, true);
            return;
        }

        char line[400];
        snprintf(line, sizeof(line), tr("\"%s\" is in the Workshop download \"%s\". Copy it into the game folder to see it in 3D, wear it and add it to your inventory - only the files it needs, CS2's own stay as they are."),
            picked->name.c_str(), picked->title.empty() ? picked->item.c_str() : picked->title.c_str());
        UI::Note(line);

        if (check.verdict == ModelCheck::Verdict::MissingParts)
        {
            char parts[600];
            snprintf(parts, sizeof(parts), "%s: %s", tr(ModelCheck::Explain(check.verdict)), check.detail.c_str());
            UI::Note(parts);
        }

        if (UI::Button("Copy it into the game##pm_ws_copy", ImVec2(-1.0f, 0.0f), UI::Kind::Primary, !progress.busy))
            WorkshopModels::StartCopy(*picked);
    }

    // ── World -> Gun & knife models: custom weapon models as their own inventory items ──
    std::string g_pickedWeaponModel;                       // the list's pick (a file in the game folder or a Workshop one)
    std::unordered_map<std::string, std::uint16_t> g_weaponModelAs;   // the gun / knife it comes as, per model (you can change it)
    std::string g_addAfterCopy;                            // a Workshop model being copied, then added
    std::string g_weaponAddedText;
    bool g_weaponAddedOk = true;
    double g_weaponAddedAt = -100.0;
    bool g_weaponCopyWasBusy = false;

    // "weapons/models/knife/knife_karambit/weapon_knife_karambit.vmdl" -> "knife_karambit"
    std::string FolderOfModel(const std::string& path)
    {
        const std::size_t slash = path.find_last_of('/');
        const std::size_t parent = slash != std::string::npos && slash > 0 ? path.find_last_of('/', slash - 1) : std::string::npos;
        return slash != std::string::npos && parent != std::string::npos ? path.substr(parent + 1, slash - parent - 1) : std::string();
    }

    std::string ShortModelName(const std::string& path)
    {
        const std::size_t slash = path.find_last_of('/');
        std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
        if (name.size() > 5 && name.compare(name.size() - 5, 5, ".vmdl") == 0)
            name.resize(name.size() - 5);
        return name;
    }

    // the gun / knife a weapon skeleton belongs to (the stock models' folders are named after their skeletons), 0 = none
    std::uint16_t DefinitionForSkeleton(const std::string& skeleton)
    {
        if (skeleton.empty())
            return 0;

        for (const ItemDefinitionInfo& item : Skins::g_ItemSchema.GetItems())
            if ((item.isWeapon || item.isKnife) && !item.modelName.empty() && FolderOfModel(item.modelName) == skeleton)
                return item.definitionIndex;

        return 0;
    }

    // every gun and knife, by name (what a custom model can come as)
    const std::vector<const ItemDefinitionInfo*>& GunsAndKnives()
    {
        static std::vector<const ItemDefinitionInfo*> list;   // render thread

        if (list.empty())
        {
            for (const ItemDefinitionInfo& item : Skins::g_ItemSchema.GetItems())
                if ((item.isWeapon || item.isKnife) && !item.modelName.empty() && !item.displayName.empty())
                    list.push_back(&item);

            std::sort(list.begin(), list.end(), [](const ItemDefinitionInfo* a, const ItemDefinitionInfo* b) { return a->displayName < b->displayName; });
        }

        return list;
    }

    void AddWeaponModelItem(const std::string& path, std::uint16_t definition)
    {
        const ItemDefinitionInfo* info = Skins::g_ItemSchema.GetItem(definition);

        if (!info)
            return;

        Unboxer::Item item;
        item.kind = Unboxer::Kind::Drop;
        item.definition = definition;
        item.quality = info->isKnife ? 3 : 4;   // a knife: the star
        const int tier = Cases::ItemTier(definition);
        item.rarity = Cases::Rarity(static_cast<Cases::Tier>(tier >= 0 ? tier : static_cast<int>(info->isKnife ? Cases::TierCovert : Cases::TierMilSpec)));
        item.customName = ShortModelName(path);   // CS2 lists it under the model's name
        item.model = path;
        Unboxer::AddItem(item, 1);

        char done[400];
        snprintf(done, sizeof(done), tr("\"%s\" is in your inventory as a %s - equip it in CS2's inventory; in a match it's drawn in this model."),
            item.customName.c_str(), info->displayName.c_str());
        g_weaponAddedText = done;
        g_weaponAddedOk = true;
        g_weaponAddedAt = ImGui::GetTime();
    }

    void RenderWeaponModels()
    {
        if (!UI::BeginPanel("##world_weapon_models", ImVec2(0.0f, 0.0f), "Gun & knife models"))
        {
            UI::EndPanel();
            return;
        }

        const std::vector<std::string>& loose = WorkshopModels::GameFolderModels(ModelCheck::Target::Weapon);
        const std::vector<WorkshopModels::Model>& workshop = WorkshopModels::List();

        if (UI::Button("Look for models again##wm_rescan", ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
        {
            WorkshopModels::GameFolderModels(ModelCheck::Target::Weapon, true);
            WorkshopModels::Rescan();
            g_workshopVerdicts.clear();
        }

        // a Workshop model copied for adding: added now
        const WorkshopModels::Progress progress = WorkshopModels::GetProgress();

        if (g_weaponCopyWasBusy && !progress.busy && progress.done && !g_addAfterCopy.empty())
        {
            WorkshopModels::GameFolderModels(ModelCheck::Target::Weapon, true);

            if (progress.ok && progress.path == g_addAfterCopy)
            {
                const auto as = g_weaponModelAs.find(g_addAfterCopy);
                if (as != g_weaponModelAs.end() && as->second)
                    AddWeaponModelItem(g_addAfterCopy, as->second);
            }
            else
            {
                g_weaponAddedText = std::string(tr("Not copied")) + ": " + progress.error;
                g_weaponAddedOk = false;
                g_weaponAddedAt = ImGui::GetTime();
            }

            g_addAfterCopy.clear();
        }

        g_weaponCopyWasBusy = progress.busy;

        // the models: files in the game folder, then the Workshop downloads' ones not copied yet
        struct Entry
        {
            std::string path;
            const WorkshopModels::Model* workshop = nullptr;
            ModelCheck::Result check;
        };
        std::vector<Entry> entries;

        for (const std::string& path : loose)
            entries.push_back({ path, nullptr, ModelCheck::Check(path, ModelCheck::Target::Weapon) });

        for (const WorkshopModels::Model& model : workshop)
            if (model.target == ModelCheck::Target::Weapon && !std::binary_search(loose.begin(), loose.end(), model.path))
                entries.push_back({ model.path, &model, WorkshopModels::Check(model) });

        if (entries.empty())
        {
            UI::Note("No gun or knife models yet: put model files (.vmdl_c) in csgo\\weapons\\models, or subscribe to a Workshop item with gun / knife models.");
            UI::EndPanel();
            return;
        }

        const Entry* picked = nullptr;

        if (ImGui::BeginChild("##wm_list", ImVec2(0.0f, S(170.0f)), ImGuiChildFlags_None, ImGuiWindowFlags_None))
        {
            for (const Entry& entry : entries)
            {
                const bool approvedModel = ModelCheck::Approved(entry.path);
                const bool bad = !ModelCheck::Loads(entry.check.verdict) && !approvedModel;
                const std::string tag = approvedModel ? tr("approved") : bad ? tr(ModelCheck::Tag(entry.check.verdict)) : "";
                char label[480];
                snprintf(label, sizeof(label), "%s   (%s)%s%s%s##wm_%s", ShortModelName(entry.path).c_str(),
                    entry.check.skeleton.empty() ? "?" : entry.check.skeleton.c_str(), tag.empty() ? "" : "   - ", tag.c_str(),
                    entry.workshop ? "   [Workshop]" : "", entry.path.c_str());

                ImGui::PushStyleColor(ImGuiCol_Text, approvedModel ? APPROVED_COLOUR : bad ? UI::Col::Danger
                    : entry.check.verdict == ModelCheck::Verdict::MissingParts ? UI::Col::Warning : UI::Col::Text);

                if (ImGui::Selectable(label, entry.path == g_pickedWeaponModel))
                    g_pickedWeaponModel = entry.path;

                ImGui::PopStyleColor();

                if (entry.path == g_pickedWeaponModel)
                    picked = &entry;
            }
        }
        ImGui::EndChild();

        if (!picked)
        {
            UI::Note("Pick a model to add it to your inventory as its own gun / knife.");
            UI::EndPanel();
            return;
        }

        const ModelCheck::Result& check = picked->check;
        const bool approved = ModelCheck::Approved(picked->path);
        const bool blocked = !ModelCheck::Loads(check.verdict) && !approved && !ModelCheck::Allowed(picked->path);
        const float width = ImGui::GetContentRegionAvail().x;

        if (blocked)
        {
            const int clicked = RenderModelProblem(check, width, "Add it anyway (it may crash CS2)##wm_anyway");
            if (clicked == 1)
                ModelCheck::Allow(picked->path);
            else if (clicked == 2)
                SetModelApproved(picked->path, true);
        }
        else
        {
            if (approved)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, APPROVED_COLOUR);
                ImGui::TextUnformatted(tr("Approved - you marked this model OK."));
                ImGui::PopStyleColor();
            }
            else if (check.verdict == ModelCheck::Verdict::MissingParts)
            {
                char parts[600];
                snprintf(parts, sizeof(parts), "%s: %s", tr(ModelCheck::Explain(check.verdict)), check.detail.c_str());
                UI::Note(parts);

                if (UI::Button("Model is OK - mark it approved##wm_approve", ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
                    SetModelApproved(picked->path, true);
            }

            // the gun / knife it comes as: the one its skeleton is made for, or your pick
            std::uint16_t& as = g_weaponModelAs[picked->path];
            if (!as)
                as = DefinitionForSkeleton(check.skeleton);

            const ItemDefinitionInfo* chosen = as ? Skins::g_ItemSchema.GetItem(as) : nullptr;
            ImGui::TextUnformatted(tr("It comes as (CS2's inventory, inspect and animations)"));
            ImGui::SetNextItemWidth(-1.0f);

            if (ImGui::BeginCombo("##wm_as", chosen ? chosen->displayName.c_str() : "-", ImGuiComboFlags_HeightLarge))
            {
                for (const ItemDefinitionInfo* item : GunsAndKnives())
                {
                    char label[200];
                    snprintf(label, sizeof(label), "%s##wm_as_%u", item->displayName.c_str(), static_cast<unsigned>(item->definitionIndex));

                    if (ImGui::Selectable(label, item->definitionIndex == as))
                        as = item->definitionIndex;
                }

                ImGui::EndCombo();
            }

            if (chosen && !check.skeleton.empty() && FolderOfModel(chosen->modelName) != check.skeleton)
            {
                char warn[300];
                snprintf(warn, sizeof(warn), tr("Made for %s, not %s - it can look stretched or broken in your hands."), check.skeleton.c_str(),
                    FolderOfModel(chosen->modelName).c_str());
                Warning(warn);
            }

            char button[260];
            const int written = snprintf(button, sizeof(button), tr("Add \"%s\" to your inventory"), ShortModelName(picked->path).c_str());
            if (written > 0 && written < static_cast<int>(sizeof(button)) - 9)
                std::strcat(button, "##wm_add");

            if (UI::Button(button, ImVec2(-1.0f, 0.0f), UI::Kind::Primary, chosen != nullptr && !progress.busy))
            {
                if (picked->workshop)
                {
                    // out of its Workshop download first (only the files it needs), then added
                    if (WorkshopModels::StartCopy(*picked->workshop))
                    {
                        g_addAfterCopy = picked->path;
                        g_weaponCopyWasBusy = true;
                    }
                }
                else
                {
                    AddWeaponModelItem(picked->path, as);
                }
            }

            if (progress.busy && progress.path == g_addAfterCopy)
            {
                char copying[300];
                snprintf(copying, sizeof(copying), tr("Copying %s... %d files (%.1f MB)"), progress.path.c_str(), progress.files,
                    static_cast<double>(progress.bytes) / (1024.0 * 1024.0));
                UI::Note(copying);
            }
        }

        if (ImGui::GetTime() - g_weaponAddedAt < 8.0 && !g_weaponAddedText.empty())
            UI::Status(g_weaponAddedOk, g_weaponAddedText.c_str());

        UI::Note("Each one becomes its own gun / knife in your inventory, named after the model - your other skins stay as they are. In a match it's drawn in its model (first and third person, only on your screen); CS2's inspect and menus show the gun / knife it comes as. Models (.vmdl_c) in csgo\\weapons\\models show here, and the ones in your Workshop downloads.");
        UI::EndPanel();
    }

    void RenderPlayerModel()
    {
        if (!UI::BeginPanel("##world_model", ImVec2(0.0f, 0.0f), "Player model"))
        {
            UI::EndPanel();
            return;
        }

        if (UI::Toggle("My own player model##pm_on", &Config::menu.playerModelOn))
        {
            if (Config::menu.playerModelOn && !g_pickedModel.empty())
                Config::menu.playerModel = g_pickedModel;   // the pick is worn now
            MenuState::MarkDirty();
        }

        if (!g_modelsScanned)
            ScanModels();

        if (g_pickedModel.empty())
            g_pickedModel = Config::menu.playerModel;

        if (UI::Button("Look for models again##pm_rescan", ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
            ScanModels();

        UI::Search("##pm_search", "Search models...", &g_modelSearch);
        std::string search = g_modelSearch;
        for (char& c : search)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        if (g_models.empty())
        {
            UI::Note("No models in the game folder yet.");
        }
        else
        {
            // each model's check (ModelCheck reads its file): a few per frame, the list tags them as they come
            int checks = 0;
            for (ModelFile& file : g_models)
            {
                if (file.verdict >= 0)
                    continue;
                if (++checks > 4)
                    break;
                file.verdict = static_cast<int>(ModelCheck::Check(file.path).verdict);
            }

            std::vector<const ModelFile*> shown;
            for (const ModelFile& file : g_models)
                if (search.empty() || file.search.find(search) != std::string::npos)
                    shown.push_back(&file);

            if (ImGui::BeginChild("##pm_list", ImVec2(0.0f, S(200.0f)), ImGuiChildFlags_None, ImGuiWindowFlags_None))
            {
                ImGuiListClipper clipper;
                clipper.Begin(static_cast<int>(shown.size()));

                while (clipper.Step())
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
                {
                    const ModelFile& file = *shown[static_cast<std::size_t>(row)];
                    const bool selected = g_pickedModel == file.path;
                    const auto verdict = static_cast<ModelCheck::Verdict>(file.verdict);
                    const bool approvedModel = ModelCheck::Approved(file.path);
                    const bool bad = file.verdict >= 0 && !ModelCheck::Loads(verdict) && !approvedModel;
                    char label[400];
                    if (file.verdict > 0 || approvedModel)   // what's wrong with it (or that you approved it), in the list
                        snprintf(label, sizeof(label), "%s   (%s)   - %s##%s", file.name.c_str(), file.folder.c_str(),
                            approvedModel ? tr("approved") : tr(ModelCheck::Tag(verdict)), file.path.c_str());
                    else
                        snprintf(label, sizeof(label), "%s   (%s)##%s", file.name.c_str(), file.folder.c_str(), file.path.c_str());

                    ImGui::PushStyleColor(ImGuiCol_Text, approvedModel ? APPROVED_COLOUR : bad ? UI::Col::Danger : verdict == ModelCheck::Verdict::MissingParts ? UI::Col::Warning
                        : file.verdict < 0 ? UI::Col::TextDim : UI::Col::Text);
                    const bool clicked = ImGui::Selectable(label, selected);
                    ImGui::PopStyleColor();

                    // a click picks it; with "My own player model" on it's worn at once (on both sides)
                    if (clicked && !selected)
                    {
                        g_pickedModel = file.path;

                        if (Config::menu.playerModelOn)
                        {
                            Config::menu.playerModel = file.path;
                            MenuState::MarkDirty();
                        }
                    }
                }
            }
            ImGui::EndChild();

        }

        RenderWorkshopModels(search);

        if (Config::menu.playerModelOn && !Config::menu.playerModel.empty() && !ModelCheck::Usable(Config::menu.playerModel))
        {
            char line[400];
            snprintf(line, sizeof(line), "%s - %s", tr(ModelCheck::Title(ModelCheck::Check(Config::menu.playerModel).verdict)),
                tr("not worn (it can crash CS2): you keep your agent. Pick another model, or \"Load it anyway\" above."));
            Warning(line);
        }
        else if (Config::menu.playerModelOn && SkinChanger::CustomPlayerModelFailed(Config::menu.playerModel))
        {
            Warning("That model didn't load (CS2 showed its ERROR model) - it isn't a player model, or it was made for another CS2 version.");
        }

        UI::Note("Red = can crash CS2 (outdated: made for an older CS2 / incomplete / damaged) or not a body (arms / prop): those aren't loaded - not in the 3D view, the inspect or a match. Orange = some parts missing (its first-person arms, a material): it still loads. Purple = approved: you marked it \"Model is OK\".");

        static const std::string folder = [] { const std::u8string text = ModelsFolder().u8string(); return std::string(text.begin(), text.end()); }();
        char where[400];
        snprintf(where, sizeof(where), tr("Put model files (.vmdl_c) in %s - they show up here. Only you see it."), folder.c_str());
        UI::Note(where);
        UI::EndPanel();
    }
}

void SetModelApproved(const std::string& model, bool approved)
{
    std::vector<std::string>& list = Config::menu.approvedModels;
    const auto it = std::find(list.begin(), list.end(), model);

    if (approved && it == list.end())
        list.push_back(model);
    else if (!approved && it != list.end())
        list.erase(it);
    else
        return;

    ModelCheck::SetApproved(list);
    MenuState::MarkDirty();
}

void KeepWorldPreview(bool onScreen, bool otherTabUsesIt)
{
    if (onScreen || !g_previewActive)
        return;

    g_previewActive = false;

    if (!otherTabUsesIt)
        ModelPreview::Close();   // CS2's hidden preview panel goes too
}

namespace
{
    // World -> Player model, its right column: the picked model in 3D, and adding it to your inventory
    void RenderPlayerModelPicked()
    {
        if (!UI::BeginPanel("##world_model_picked", ImVec2(0.0f, 0.0f), "In your inventory"))
        {
            UI::EndPanel();
            return;
        }

        const auto picked = std::find_if(g_models.begin(), g_models.end(), [](const ModelFile& f) { return f.path == g_pickedModel; });

        if (picked != g_models.end())
            RenderAddModelToInventory(*picked);
        else
            UI::Note("Pick a model on the left to see it here, wear it, or add it to your inventory as an agent.");

        UI::EndPanel();
    }
}

// The World tab: a side menu and one page at a time (only that page is drawn - the tab used to draw all 13 panels every
// frame, the model lists and the 3D preview included).
void RenderWorldPage()
{
    struct Page { const char* label; ImWchar icon; };
    static constexpr Page PAGES[] = {
        { "Sky and weather##wp", 0xE430 /* wb_sunny */ },
        { "Hits and kills##wp", 0xE1B3 /* gps_fixed */ },
        { "Tracers and smoke##wp", 0xE3A5 /* blur_on */ },
        { "Celebrations##wp", 0xEA65 /* celebration */ },
        { "Player model##wp", 0xE7FD /* person */ },
        { "Gun and knife models##wp", 0xE574 /* category */ },
        { "Hands##wp", 0xE925 /* pan_tool */ },
    };
    constexpr int PLAYER_MODEL_PAGE = 4;
    static int page = 0;

    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float sideWidth = S(190.0f);

    if (ImGui::BeginChild("##world_pages", ImVec2(sideWidth, available.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
    {
        for (int i = 0; i < static_cast<int>(std::size(PAGES)); ++i)
            if (UI::SideTab(PAGES[i].label, PAGES[i].icon, page == i, ImGui::GetContentRegionAvail().x, S(34.0f)))
                page = i;
    }
    ImGui::EndChild();

    // the player model's 3D preview only runs on its own page
    if (page != PLAYER_MODEL_PAGE && g_previewActive)
    {
        g_previewActive = false;
        ModelPreview::Close();
    }

    ImGui::SameLine();

    if (!ImGui::BeginChild("##world_page", ImVec2(0.0f, available.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
    {
        ImGui::EndChild();
        return;
    }

    // two columns for the pages with a few panels, one for the model pages (their lists and the preview want the room)
    const auto columns = [](void (*left)(), void (*right)())
    {
        const ImVec2 room = ImGui::GetContentRegionAvail();
        const float half = std::floor((room.x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);

        if (ImGui::BeginChild("##wp_left", ImVec2(half, room.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
            left();
        ImGui::EndChild();
        ImGui::SameLine();

        if (ImGui::BeginChild("##wp_right", ImVec2(0.0f, room.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
            if (right)
                right();
        ImGui::EndChild();
    };

    switch (page)
    {
    case 0:
        columns([] { RenderThemes(); RenderWeather(); RenderFrost(); RenderFrostGuns(); }, [] { RenderColours(); RenderSkyFog(); RenderWet(); });
        break;
    case 1:
        columns([] { RenderHitKill(); }, [] { RenderScreen(); RenderRagdolls(); });
        break;
    case 2:
        columns([] { RenderTracers(); }, [] { RenderSmoke(); });
        break;
    case 3:
        RenderFun();
        break;
    case 4:
        columns([] { RenderPlayerModel(); }, [] { RenderPlayerModelPicked(); });
        break;
    case 5:
        RenderWeaponModels();
        break;
    default:
        RenderHands();
        break;
    }

    ImGui::EndChild();
}
