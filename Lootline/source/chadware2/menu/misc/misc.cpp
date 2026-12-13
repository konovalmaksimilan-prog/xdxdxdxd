#include "misc.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../menu.h"
#include "../ui/ui.h"
#include "../ui_scale.h"
#include "../../config/config.h"
#include "../../features/movement/movement.h"
#include "../../features/skinchanger/skinchanger.h"
#include "../../features/unboxer/unboxer.h"
#include "../../features/name/name_changer.h"
#include "../../../../external/imgui/imgui_stdlib.h"

#include <Windows.h>

namespace
{
    // translated, wrapped, in a colour (warnings)
    void Colored(ImU32 color, const char* text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(tr(text));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }

    void StatRow(const char* label)
    {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::PushStyleColor(ImGuiCol_Text, UI::Col::TextDim);
        ImGui::TextUnformatted(tr(label));
        ImGui::PopStyleColor();
        ImGui::TableSetColumnIndex(1);
    }

    void Dim(const char* text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, UI::Col::TextFaint);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
    }

    void RenderBhop()
    {
        if (UI::BeginPanel("##misc_bhop", ImVec2(0.0f, 0.0f), "Bunnyhop"))
        {
            if (MenuState::KeyToggle("Bunnyhop##bhop", &Config::menu.bhop, MenuState::KeyBhop))
                MenuState::MarkDirty();

            UI::Hint("Hold SPACE to hop. Only while the menu is closed.");

            if (Config::menu.bhop && UI::Toggle("Auto strafe##auto_strafe", &Config::menu.autoStrafe))
                MenuState::MarkDirty();

            if (Config::menu.bhop && Config::menu.autoStrafe)
                UI::Hint("In the air, turn the mouse left and right: A / D follow it, and that's what builds speed. Let go of W in the air. Holding A or D yourself turns it off for that moment.");

            if (Movement::JumpButton() == Movement::ButtonLookup::NotFound)
                Colored(UI::Col::Danger, "Couldn't find the game's jump button - a CS2 update changed it.");

            // the jumpbug: its switch, the key you hold for it in the chip
            if (MenuState::KeyToggle("Jumpbug##jumpbug", &Config::menu.jumpbug, MenuState::KeyJumpbug))
                MenuState::MarkDirty();

            if (!Movement::JumpbugAvailable())
                Colored(UI::Col::Danger, "Couldn't find the game's trace functions - a CS2 update changed them.");
            else if (Config::menu.jumpbug)
                UI::Hint("Hold the key while you fall: you stay crouched in the air and jump the moment you'd land - no fall damage. CS2's timing makes it miss sometimes.");
        }
        UI::EndPanel();
    }

    // A float slider with its number ("%.1f"), rounded to `step`. True = changed.
    bool StepSlider(const char* id, const char* label, float* value, float minValue, float maxValue, float step, const char* format)
    {
        char text[24];
        snprintf(text, sizeof(text), format, *value);

        if (!UI::Slider(id, label, value, minValue, maxValue, text))
            return false;

        *value = std::clamp(std::round(*value / step) * step, minValue, maxValue);
        return true;
    }

    // Misc -> View: your camera's FOV, how your gun sits on screen, and the picture's aspect ratio.
    void RenderFov(const Movement::Stats& stats)
    {
        if (UI::BeginPanel("##misc_fov", ImVec2(0.0f, 0.0f), "View"))
        {
            UI::SectionTitle("Camera FOV");

            if (MenuState::KeyToggle("FOV changer##fov_changer", &Config::menu.fovChanger, MenuState::KeyFov))
                MenuState::MarkDirty();

            if (Config::menu.fovChanger)
            {
                char value[16];
                snprintf(value, sizeof(value), "%.0f", Config::menu.fov);

                if (UI::Slider("##fov_value", "FOV", &Config::menu.fov, 60.0f, 150.0f, value))
                {
                    Config::menu.fov = std::round(std::clamp(Config::menu.fov, 60.0f, 150.0f));
                    MenuState::MarkDirty();
                }

                if (UI::Button("Reset to 90##fov_reset", ImVec2(-1.0f, 0.0f), UI::Kind::Ghost))
                {
                    Config::menu.fov = 90.0f;
                    MenuState::MarkDirty();
                }

                if (stats.alive && stats.scoped)
                    Colored(UI::Col::Warning, "Paused while you're scoped.");
            }

            // ── the viewmodel: your gun's FOV and where it sits (any value - after the game's own 60-68 limit) ──
            UI::SectionTitle("Viewmodel");

            if (UI::Toggle("Change the viewmodel##vm_on", &Config::menu.viewmodelEnabled, Movement::ViewmodelAvailable()))
                MenuState::MarkDirty();

            if (!Movement::ViewmodelAvailable())
                Colored(UI::Col::Danger, "Couldn't find the game's viewmodel settings - a CS2 update changed them.");

            if (Config::menu.viewmodelEnabled && Movement::ViewmodelAvailable())
            {
                bool vm = false;
                vm |= StepSlider("##vm_fov", "Viewmodel FOV", &Config::menu.viewmodelFov, 40.0f, 130.0f, 1.0f, "%.0f");
                vm |= StepSlider("##vm_x", "Left / right (X)", &Config::menu.viewmodelX, -10.0f, 10.0f, 0.1f, "%.1f");
                vm |= StepSlider("##vm_y", "Forward / back (Y)", &Config::menu.viewmodelY, -10.0f, 10.0f, 0.1f, "%.1f");
                vm |= StepSlider("##vm_z", "Up / down (Z)", &Config::menu.viewmodelZ, -10.0f, 10.0f, 0.1f, "%.1f");

                // CS:GO's viewmodel_presetpos
                struct Preset { const char* label; float fov, x, y, z; };
                static constexpr Preset presets[] = { { "Desktop##vm_desktop", 60.0f, 1.0f, 1.0f, -1.0f },
                    { "Couch##vm_couch", 54.0f, 0.0f, 0.0f, -1.5f }, { "Classic##vm_classic", 68.0f, 2.5f, 0.0f, -1.5f } };
                const float third = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f);

                for (int i = 0; i < 3; ++i)
                {
                    if (i)
                        ImGui::SameLine();

                    if (UI::Button(presets[i].label, ImVec2(i == 2 ? -1.0f : third, 0.0f), UI::Kind::Secondary))
                    {
                        Config::menu.viewmodelFov = presets[i].fov;
                        Config::menu.viewmodelX = presets[i].x;
                        Config::menu.viewmodelY = presets[i].y;
                        Config::menu.viewmodelZ = presets[i].z;
                        vm = true;
                    }
                }

                if (vm)
                    MenuState::MarkDirty();
            }

            // ── the aspect ratio: the picture stretched without changing the resolution ──
            UI::SectionTitle("Aspect ratio");

            if (UI::Toggle("Stretch the picture##ar_on", &Config::menu.aspectRatioOn))
                MenuState::MarkDirty();

            if (Config::menu.aspectRatioOn)
            {
                struct Ratio { const char* label; float value; };
                static constexpr Ratio ratios[] = { { "4:3##ar_43", 4.0f / 3.0f }, { "5:4##ar_54", 1.25f }, { "16:10##ar_1610", 1.6f },
                    { "16:9##ar_169", 16.0f / 9.0f } };
                const float quarter = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 3.0f) / 4.0f);

                for (int i = 0; i < 4; ++i)
                {
                    if (i)
                        ImGui::SameLine();

                    const bool current = std::fabs(Config::menu.aspectRatio - ratios[i].value) < 0.005f;

                    if (UI::Button(ratios[i].label, ImVec2(i == 3 ? -1.0f : quarter, 0.0f), current ? UI::Kind::Primary : UI::Kind::Secondary))
                    {
                        Config::menu.aspectRatio = ratios[i].value;
                        MenuState::MarkDirty();
                    }
                }

                if (StepSlider("##ar_value", "Aspect ratio", &Config::menu.aspectRatio, 0.8f, 2.4f, 0.01f, "%.2f"))
                    MenuState::MarkDirty();

                UI::Hint("Stretched like a 4:3 resolution on your screen (wider models, the HUD too) - your resolution stays.");
            }

            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(UI::Col::TextDim), "%s", tr("The menu on a stretched resolution"));
            static const char* const stretchModes[] = { "Normal", "Crisp", "Off" };
            int stretchMode = Config::menu.stretchMode;

            if (UI::Segmented("##stretch_mode", stretchModes, &stretchMode))
            {
                Config::menu.stretchMode = stretchMode;
                MenuState::MarkDirty();
            }

            UI::Hint(stretchMode == 0 ? "Normal: the menu keeps its proportions and the mouse lines up on stretched 4:3." :
                stretchMode == 1 ? "Crisp: sharpest text, but the menu is stretched wide like the game." :
                                   "Off: no correction (may be cut off on stretched resolutions).");
        }
        UI::EndPanel();
    }

    void RenderSpeed(const Movement::Stats& stats)
    {
        if (UI::BeginPanel("##misc_speed", ImVec2(0.0f, 0.0f), "Speed Meter"))
        {
            if (UI::Toggle("Show speed on screen##speed_meter", &Config::menu.speedHud))
                MenuState::MarkDirty();

            UI::Gap(4.0f);

            // the speed, big, and the top speed on the right
            char speed[16];
            snprintf(speed, sizeof(speed), stats.alive ? "%.0f" : "--", stats.speed);

            const float lineTop = ImGui::GetCursorPosY();
            ImGui::PushFont(UI::FontHeading ? UI::FontHeading : ImGui::GetFont(), ImGui::GetStyle().FontSizeBase * 2.2f);
            ImGui::TextUnformatted(speed);
            const float bigHeight = ImGui::GetItemRectSize().y;
            ImGui::PopFont();

            ImGui::SameLine();
            ImGui::SetCursorPosY(lineTop + bigHeight - ImGui::GetTextLineHeight() - S(2.0f));
            Dim(stats.alive ? "u/s" : tr("not in game"));

            char top[32];
            snprintf(top, sizeof(top), "%s %.0f", tr("top"), stats.topSpeed);
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(top).x));
            Dim(top);
            ImGui::SetCursorPosY(lineTop + bigHeight + S(4.0f));

            // bar: 0 .. 450 u/s
            const float fraction = stats.alive ? std::clamp(stats.speed / 450.0f, 0.0f, 1.0f) : 0.0f;
            const ImVec2 barMin = ImGui::GetCursorScreenPos();
            const ImVec2 barMax(barMin.x + ImGui::GetContentRegionAvail().x, barMin.y + S(4.0f));
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(barMin, barMax, UI::Col::Raised, S(2.0f));
            draw->AddRectFilled(barMin, ImVec2(barMin.x + (barMax.x - barMin.x) * fraction, barMax.y), UI::Col::Accent, S(2.0f));
            ImGui::Dummy(ImVec2(barMax.x - barMin.x, S(4.0f)));
            UI::Gap(6.0f);

            if (ImGui::BeginTable("##speed_stats", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
            {
                ImGui::TableSetupColumn("##k", ImGuiTableColumnFlags_WidthStretch, 0.9f);
                ImGui::TableSetupColumn("##v", ImGuiTableColumnFlags_WidthStretch, 1.6f);

                StatRow("Last hop");
                if (stats.haveHop)
                {
                    ImGui::Text("%.0f", stats.lastTakeoff);
                    ImGui::SameLine();
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(stats.lastGain >= 0.0f ? UI::Col::Success : UI::Col::Danger), "%+.0f", stats.lastGain);
                    ImGui::SameLine();
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(stats.lastPerfect ? UI::Col::Success : UI::Col::Warning), "%s",
                        stats.lastPerfect ? tr("PERFECT") : tr("late"));
                }
                else
                {
                    Dim("--");
                }

                StatRow("On ground");
                if (stats.haveHop)
                    ImGui::Text("%.0f ms", stats.lastGroundMs);
                else
                    Dim("--");

                StatRow("Hops");
                ImGui::Text("%d", stats.hops);

                StatRow("Perfect");
                ImGui::Text("%d", stats.perfect);
                ImGui::SameLine();
                char share[16];
                snprintf(share, sizeof(share), "(%d%%)", stats.hops ? stats.perfect * 100 / stats.hops : 0);
                Dim(share);

                StatRow("Streak");
                ImGui::Text("%d", stats.streak);
                ImGui::SameLine();
                char best[32];
                snprintf(best, sizeof(best), "%s %d", tr("best"), stats.bestStreak);
                Dim(best);

                ImGui::EndTable();
            }

            UI::Gap(4.0f);

            if (UI::Button("Reset stats##speed_reset", ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
                Movement::ResetStats();

            UI::Hint("PERFECT = you jumped the tick you landed and kept your speed. Counts hops you do by hand too.");
        }
        UI::EndPanel();
    }

    void RenderSniperCrosshair()
    {
        if (UI::BeginPanel("##misc_sniper_crosshair", ImVec2(0.0f, 0.0f), "Sniper Crosshair"))
        {
            if (UI::Toggle("Your crosshair on snipers##sniper_crosshair", &Config::menu.sniperCrosshair))
                MenuState::MarkDirty();

            if (!Movement::SniperCrosshairAvailable())
                Colored(UI::Col::Warning, "Not available: its signature wasn't found (Settings -> Check signatures).");
            else
                UI::Hint("The AWP, SSG 08, SCAR-20 and G3SG1 show the crosshair you set in CS2 while you're not scoped.");
        }
        UI::EndPanel();
    }
}

namespace
{
    // Misc -> Name: what everyone in the match sees you as - still or animated.
    void RenderName()
    {
        if (!UI::BeginPanel("##misc_name", ImVec2(0.0f, 0.0f), "Name"))
        {
            UI::EndPanel();
            return;
        }

        if (UI::Toggle("Change my name##name_on", &Config::menu.nameChanger, NameChanger::Available()))
            MenuState::MarkDirty();

        if (!NameChanger::Available())
            Colored(UI::Col::Danger, "Couldn't find the game's name setting - a CS2 update changed it.");

        static constexpr const char* modes[] = { "Still##name_mode", "Scroll##name_mode", "Typewriter##name_mode", "Cycle##name_mode" };
        if (UI::Segmented("##name_animation", modes, &Config::menu.nameAnimation))
            MenuState::MarkDirty();

        if (Config::menu.nameAnimation != 3)
        {
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputTextWithHint("##name_text", tr("Your name"), &Config::menu.customName))
                MenuState::MarkDirty();
        }
        else
        {
            // Cycle: a name per row, in turn
            if (Config::menu.nameList.empty())
                Config::menu.nameList.emplace_back();

            const float remove = ImGui::GetFrameHeight();
            int erase = -1;

            for (int i = 0; i < static_cast<int>(Config::menu.nameList.size()); ++i)
            {
                ImGui::PushID(i);
                char hint[32];
                snprintf(hint, sizeof(hint), "%s %d", tr("Name"), i + 1);
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - remove - ImGui::GetStyle().ItemSpacing.x);

                if (ImGui::InputTextWithHint("##name_entry", hint, &Config::menu.nameList[i]))
                    MenuState::MarkDirty();

                ImGui::SameLine();
                if (UI::IconButton("##name_remove", 0xE5CD /* close */, remove, "Take it off") && Config::menu.nameList.size() > 1)
                    erase = i;

                ImGui::PopID();
            }

            if (erase >= 0)
            {
                Config::menu.nameList.erase(Config::menu.nameList.begin() + erase);
                MenuState::MarkDirty();
            }

            if (Config::menu.nameList.size() < 12 && UI::Button("Add a name##name_add", ImVec2(-1.0f, 0.0f), UI::Kind::Secondary))
            {
                Config::menu.nameList.emplace_back();
                MenuState::MarkDirty();
            }

            if (UI::Toggle("In a random order##name_random", &Config::menu.nameRandomOrder))
                MenuState::MarkDirty();
        }

        if (Config::menu.nameAnimation > 0)
            UI::Hint("Each new name is sent to the match - your radar dot can blink with every change. Still sends it once.");

        if (Config::menu.nameAnimation > 0)
        {
            char interval[24];
            snprintf(interval, sizeof(interval), "%.1f s", Config::menu.nameInterval);

            if (UI::Slider("##name_interval", "Change every", &Config::menu.nameInterval, 0.1f, 5.0f, interval))
            {
                Config::menu.nameInterval = std::round(std::clamp(Config::menu.nameInterval, 0.1f, 5.0f) * 10.0f) / 10.0f;
                MenuState::MarkDirty();
            }
        }

        if (const std::string now = NameChanger::Current(); !now.empty())
        {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(UI::Col::TextDim), "%s", tr("Now:"));
            ImGui::SameLine();
            ImGui::PushFont(UI::FontSemibold);
            ImGui::TextUnformatted(now.c_str());
            ImGui::PopFont();
        }

        UI::Note("Everyone in the match sees it. Servers limit how often a name can change - if it stops, slow it down. Off: your Steam name back.");
        UI::EndPanel();
    }
}

void TickViewSettings()
{
    NameChanger::Tick();   // Misc -> Name (sent through the console); the stretch is Stretch's (Present)
}

void RenderMiscPage()
{
    const Movement::Stats stats = Movement::GetStats();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float half = std::floor((available.x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);

    if (ImGui::BeginChild("##misc_left", ImVec2(half, available.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
    {
        RenderBhop();
        RenderFov(stats);
    }
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("##misc_right", ImVec2(0.0f, available.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground))
    {
        RenderSpeed(stats);
        RenderName();
        RenderSniperCrosshair();
    }
    ImGui::EndChild();
}
