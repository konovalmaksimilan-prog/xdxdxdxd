#include "advanced.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../menu.h"
#include "../ui/ui.h"
#include "../ui_scale.h"
#include "../../config/config.h"
#include "../../features/effects/effects.h"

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

    void Switch(const char* label, bool* value)
    {
        if (UI::Toggle(label, value))
            MenuState::MarkDirty();
    }

    // World -> Weather and the kill effect, finer
    void RenderWeatherTuning()
    {
        if (!UI::BeginPanel("##adv_weather", ImVec2(0.0f, 0.0f), "Weather & effects"))
        {
            UI::EndPanel();
            return;
        }

        UI::SectionTitle("Weather");
        Tune("##adv_weather_height", "Height", &Config::menu.weatherHeight, -100.0f, 300.0f, 5.0f, "%+.0f");
        Tune("##adv_weather_spread", "Spread", &Config::menu.weatherSpread, 0.5f, 2.0f, 0.05f, "%.2fx");
        Tune("##adv_weather_rate", "Bursts / restarts", &Config::menu.weatherBurstRate, 0.25f, 4.0f, 0.05f, "%.2fx");

        Tune("##adv_rain_darken", "Rain: how dark the sky gets", &Config::menu.rainDarken, 0.0f, 0.7f, 0.01f, "%.2f");

        float cap = static_cast<float>(Config::menu.weatherCap);
        if (Tune("##adv_weather_cap", "At most (FPS guard)", &cap, 8.0f, 160.0f, 1.0f, "%.0f"))
            Config::menu.weatherCap = static_cast<int>(cap);

        UI::Hint("Spread: the gap between the effects. At most: never more effects than this - lower it if your FPS drops.");

        UI::SectionTitle("Kill effect");
        Tune("##adv_effect_height", "Height on the body", &Config::menu.killEffectHeight, 0.0f, 90.0f, 1.0f, "%.0f");
        Tune("##adv_effect_seconds", "Removed after", &Config::menu.killEffectSeconds, 1.0f, 12.0f, 0.5f, "%.1f s");
        UI::EndPanel();
    }

    // World -> Hit & kill's sounds, finer
    void RenderSoundTuning()
    {
        if (!UI::BeginPanel("##adv_sounds", ImVec2(0.0f, 0.0f), "Sounds"))
        {
            UI::EndPanel();
            return;
        }

        Tune("##adv_hit_pitch", "Hit sound pitch", &Config::menu.hitPitch, 0.5f, 2.0f, 0.05f, "%.2fx");
        Tune("##adv_kill_pitch", "Kill sound pitch", &Config::menu.killPitch, 0.5f, 2.0f, 0.05f, "%.2fx");
        Switch("Kill streak: each kill a little higher##adv_streak", &Config::menu.killStreakPitch);
        Switch("Another sound for headshots##adv_headshot", &Config::menu.headshotSoundOn);

        if (Config::menu.headshotSoundOn)
        {
            const float play = ImGui::GetFrameHeight();
            Config::menu.headshotSound = std::clamp(Config::menu.headshotSound, 0, Effects::SOUND_COUNT - 1);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - play - ImGui::GetStyle().ItemSpacing.x);

            if (ImGui::BeginCombo("##adv_headshot_sound", tr(Effects::SOUND_NAMES[Config::menu.headshotSound])))
            {
                for (int i = 0; i < Effects::SOUND_COUNT; ++i)
                {
                    if (ImGui::Selectable(tr(Effects::SOUND_NAMES[i]), Config::menu.headshotSound == i) && Config::menu.headshotSound != i)
                    {
                        Config::menu.headshotSound = i;
                        MenuState::MarkDirty();
                    }
                }

                ImGui::EndCombo();
            }

            ImGui::SameLine();
            if (UI::IconButton("##adv_headshot_play", 0xE037 /* play_arrow */, play, "Play it"))
                Effects::Preview(Config::menu.headshotSound, false);
        }

        UI::Hint("Pitch: Lootline's own sounds and your .wav (CS2's sounds play as they are). A streak: kills less than 5 s apart.");
        UI::EndPanel();
    }

    void RenderOther()
    {
        if (!UI::BeginPanel("##adv_other", ImVec2(0.0f, 0.0f), "Other"))
        {
            UI::EndPanel();
            return;
        }

        Switch("Name changer: Cycle in a random order##adv_name_random", &Config::menu.nameRandomOrder);
        Switch("Sky colour lights the map too##adv_sky_lighting", &Config::menu.skyLightingToo);
        Tune("##adv_chameleon", "Chameleon skins: seconds per colour step", &Config::menu.chameleonSeconds, 3.0f, 30.0f, 0.5f, "%.1f s");
        UI::EndPanel();
    }
}

void RenderAdvancedPage()
{
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float half = std::floor((available.x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);

    // the menu's background moved to the Themes tab (each theme its own)
    if (ImGui::BeginChild("##advanced_left", ImVec2(half, available.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
    {
        RenderWeatherTuning();
        RenderOther();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("##advanced_right", ImVec2(0.0f, available.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
        RenderSoundTuning();
    ImGui::EndChild();
}
