#pragma once

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "config.h"
#include "../../../external/json/json.hpp"

namespace internal_config
{
    class ConfigManager
    {
    public:
        using json = nlohmann::json;

        // UTF-8 text (ImGui input, config names) <-> file paths. std::filesystem::path(std::string) reads the
        // string in the Windows ANSI code page, so a config named in Russian got a garbled file name.
        static std::filesystem::path Utf8Path(const std::string& text)
        {
            return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
        }

        static std::string PathUtf8(const std::filesystem::path& path)
        {
            const std::u8string text = path.u8string();
            return std::string(reinterpret_cast<const char*>(text.data()), text.size());
        }

        static std::filesystem::path GetConfigDirectory()
        {
            // wide: a user folder with non-English letters doesn't survive the ANSI code page
            wchar_t* userProfile = nullptr;
            size_t len = 0;
            const errno_t err = _wdupenv_s(&userProfile, &len, L"USERPROFILE");

            std::filesystem::path folder;

            if (err != 0 || !userProfile || len == 0)
            {
                folder = ".lootline";
            }
            else
            {
                folder = userProfile;

                // renamed from Unboxer: its folder (items, stats, settings, prices) moves over once
                std::error_code moveError;
                const std::filesystem::path previous = folder / ".unboxer";
                folder /= ".lootline";

                if (!std::filesystem::exists(folder, moveError) && std::filesystem::exists(previous, moveError))
                    std::filesystem::rename(previous, folder, moveError);
            }

            free(userProfile);

            folder /= "configs";

            std::error_code ec;
            std::filesystem::create_directories(folder, ec);
            return folder;
        }

        static bool Save(const std::string& configName)
        {
            if (configName.empty())
                return false;

            json root;
            root["skins"] = Serialize(Config::skins);
            root["ui"] = json{ { "theme", Config::ui.themePreset } };

            std::ofstream file(GetConfigPath(configName));
            if (!file)
                return false;

            file << root.dump(4, ' ', false, json::error_handler_t::replace);
            return true;
        }

        static bool Load(const std::string& configName)
        {
            std::ifstream file(GetConfigPath(configName));
            if (!file)
                return false;

            // Read into copies and only commit a config that loaded completely. json::value() throws when a key
            // holds the wrong type (hand-edited file, other version) — uncaught, that closed the game.
            try
            {
                json root;
                file >> root;

                Config::skins_t skins = Config::skins;
                Config::ui_t ui = Config::ui;

                if (const auto found = root.find("skins"); found != root.end())
                {
                    if (found->is_object() && found->contains("config"))
                        Deserialize((*found)["config"], skins);
                    else
                        Deserialize(*found, skins);
                }
                else if (const auto legacy = root.find("skins.config"); legacy != root.end())
                {
                    Deserialize(*legacy, skins);
                }

                if (const auto found = root.find("ui"); found != root.end() && found->is_object())
                    ui.themePreset = found->value("theme", ui.themePreset);
                else if (const auto legacyTheme = root.find("ui.theme"); legacyTheme != root.end() && legacyTheme->is_string())
                    ui.themePreset = legacyTheme->get<std::string>();

                Config::skins = std::move(skins);
                Config::ui = std::move(ui);
                return true;
            }
            catch (...)
            {
                return false;
            }
        }

        // ── Menu / interface settings (global, separate from skin configs) ──────────────────────────
        static std::filesystem::path GetMenuSettingsPath()
        {
            return GetConfigDirectory().parent_path() / "menu.json";
        }

        static bool SaveMenuSettings()
        {
            const Config::menu_t& m = Config::menu;
            json root = {
                { "language", m.language },
                { "scale_mode", m.scaleMode },
                { "ui_scale", m.uiScale },
                { "font_scale", m.fontScale },
                { "width", m.width },
                { "height", m.height },
                { "animations", m.animations },
                { "anim_speed", m.animSpeed },
                { "menu_key", m.menuKey },
                { "stretch_mode", m.stretchMode },
                { "random_guns", m.randomGuns },
                { "random_stickers", m.randomStickers },
                { "random_charms", m.randomCharms },
                { "random_knife", m.randomKnife },
                { "random_gloves", m.randomGloves },
                { "random_agent", m.randomAgent },
                { "random_music_kit", m.randomMusicKit },
                { "random_every_round", m.randomEveryRound },
                { "auto_load_config", m.autoLoadConfig },
                { "notifications", m.notifications },
                { "skin_sort", m.skinSort },
                { "viewmodel_enabled", m.viewmodelEnabled },
                { "viewmodel_fov", m.viewmodelFov },
                { "viewmodel_x", m.viewmodelX },
                { "aspect_ratio_on", m.aspectRatioOn },
                { "aspect_ratio", m.aspectRatio },
                { "weather_on", m.weatherOn },
                { "weather_type", m.weatherType },
                { "weather_density", m.weatherDensity },
                { "weather_amount", m.weatherAmount },
                { "sky_lighting_too", m.skyLightingToo },
                { "charm_glow_on", m.charmGlowOn },
                { "charm_glow_colour", m.charmGlowColour },
                { "charm_glow_brightness", m.charmGlowBrightness },
                { "charm_glow_rainbow", m.charmGlowRainbow },
                { "charm_glow_pulse", m.charmGlowPulse },
                { "name_list", m.nameList },
                { "weather_height", m.weatherHeight },
                { "weather_spread", m.weatherSpread },
                { "weather_cap", m.weatherCap },
                { "weather_burst_rate", m.weatherBurstRate },
                { "kill_effect_random", m.killEffectRandom },
                { "kill_effect_height", m.killEffectHeight },
                { "kill_effect_seconds", m.killEffectSeconds },
                { "hit_pitch", m.hitPitch },
                { "kill_pitch", m.killPitch },
                { "headshot_sound_on", m.headshotSoundOn },
                { "headshot_sound", m.headshotSound },
                { "kill_streak_pitch", m.killStreakPitch },
                { "name_random_order", m.nameRandomOrder },
                { "kill_flash_on", m.killFlashOn },
                { "kill_flash_colour", m.killFlashColour },
                { "kill_flash_strength", m.killFlashStrength },
                { "kill_flash_seconds", m.killFlashSeconds },
                { "kill_flash_style", m.killFlashStyle },
                { "black_flash", m.blackFlash },
                { "smoke_colour_on", m.smokeColourOn },
                { "smoke_colour", m.smokeColour },
                { "smoke_random", m.smokeRandom },
                { "frost_on", m.frostOn },
                { "frost_amount", m.frostAmount },
                { "frost_who", m.frostWho },
                { "wet_on", m.wetOn },
                { "wetness", m.wetness },
                { "wet_rain", m.wetRain },
                { "wet_ripples", m.wetRipples },
                { "wet_ripple_direction", m.wetRippleDirection },
                { "wet_drying", m.wetDrying },
                { "wet_roofs", m.wetRoofs },
                { "wet_players", m.wetPlayers },
                { "frost_melt", m.frostMelt },
                { "frost_ice_hits", m.frostIceHits },
                { "frost_health", m.frostHealth },
                { "frost_pulse", m.frostPulse },
                { "frost_kills", m.frostKills },
                { "frost_menu_agent", m.frostMenuAgent },
                { "frost_weapons", m.frostWeapons },
                { "online_see", m.onlineOn },
                { "online_bots", m.onlineBots },
                { "rain_darken", m.rainDarken },
                { "sky_colour_on", m.skyColourOn },
                { "sky_colour", m.skyColour },
                { "sky_brightness", m.skyBrightness },
                { "brightness_on", m.brightnessOn },
                { "sky_box_on", m.skyBoxOn },
                { "sky_box", m.skyBox },
                { "fog_on", m.fogOn },
                { "fog_thickness", m.fogThickness },
                { "fog_distance", m.fogDistance },
                { "fog_colour_on", m.fogColourOn },
                { "fog_colour", m.fogColour },
                { "tracers_on", m.tracersOn },
                { "tracer_colour", m.tracerColour },
                { "tracer_rainbow", m.tracerRainbow },
                { "tracer_width", m.tracerWidth },
                { "tracer_seconds", m.tracerSeconds },
                { "tracer_glow", m.tracerGlow },
                { "tracer_impacts", m.tracerImpacts },
                { "tracer_from_gun", m.tracerFromGun },
                { "damage_numbers_on", m.damageNumbersOn },
                { "damage_colour", m.damageColour },
                { "damage_size", m.damageSize },
                { "damage_headshot_gold", m.damageHeadshotGold },
                { "celebrate_round_win", m.celebrateRoundWin },
                { "celebrate_mvp", m.celebrateMvp },
                { "celebrate_effect", m.celebrateEffect },
                { "celebrate_round_loss", m.celebrateRoundLoss },
                { "celebrate_lose_effect", m.celebrateLoseEffect },
                { "ragdoll_on", m.ragdollOn },
                { "ragdoll_mode", m.ragdollMode },
                { "ragdoll_gravity", m.ragdollGravity },
                { "ragdoll_push", m.ragdollPush },
                { "chameleon_seconds", m.chameleonSeconds },
                { "brightness", m.brightness },
                { "player_model_on", m.playerModelOn },
                { "player_model", m.playerModel },
                { "preview_spin", m.previewSpin },
                { "preview_3d", m.preview3d },
                { "approved_models", m.approvedModels },
                { "glove_look", m.gloveLook },
                { "glove_colour", m.gloveColour },
                { "glove_rainbow", m.gloveRainbow },
                { "sleeve_look", m.sleeveLook },
                { "sleeve_colour", m.sleeveColour },
                { "sleeve_rainbow", m.sleeveRainbow },
                { "picture_bg_on", m.pictureBackgroundOn },
                { "picture_bg", m.pictureBackground },
                { "hit_sound_on", m.hitSoundOn },
                { "hit_sound", m.hitSound },
                { "kill_sound_on", m.killSoundOn },
                { "kill_sound", m.killSound },
                { "effect_volume", m.effectVolume },
                { "kill_effect_on", m.killEffectOn },
                { "kill_effect", m.killEffect },
                { "kill_headshot_only", m.killHeadshotOnly },
                { "name_changer", m.nameChanger },
                { "custom_name", m.customName },
                { "name_animation", m.nameAnimation },
                { "name_interval", m.nameInterval },
                { "viewmodel_y", m.viewmodelY },
                { "viewmodel_z", m.viewmodelZ },
                { "bhop", m.bhop },
                { "jumpbug", m.jumpbug },
                { "music_volume", m.musicVolume },
                { "jumpbug_key", m.jumpbugKey },
                { "fov_changer", m.fovChanger },
                { "bhop_key", m.bhopKey },
                { "fov_key", m.fovKey },
                { "reapply_key", m.reapplyKey },
                { "fov", m.fov },
                { "speed_meter", m.speedHud },
                { "sniper_crosshair", m.sniperCrosshair },
                { "show_tips", m.showTips },
                { "upgrader_sounds", m.upgraderSounds },
                { "reapply_on_spawn", m.reapplyOnSpawn },
                { "patch_camera_fix", m.patchCameraFix },
                { "auto_strafe", m.autoStrafe },
                { "shuffle_every_round", m.shuffleEveryRound },
                { "local_spray", m.localSpray },
                { "scoreboard_pin", m.scoreboardPin },
                { "armory_lootline", m.armoryLootline },
                { "menu_style", m.menuStyle },
                { "currency", m.currency },
                { "cs2_prices", m.cs2Prices },
                { "cs2_price_total", m.cs2PriceTotal },
                { "buy_keys_lootline", m.buyKeysLootline },
                { "chat_drops", m.chatDrops },
            };

            json recent = json::array();
            for (const Config::recent_skin_t& entry : m.recentSkins)
                recent.push_back({ { "definition_index", entry.definitionIndex }, { "paint_kit", entry.paintKit } });

            root["recent_skins"] = recent;

            json palettes = json::array();
            for (const Config::palette_t& p : m.palettes)
                palettes.push_back(json::array({ p.mode, p.a, p.b, p.c }));
            root["palettes"] = palettes;

            // the Themes tab: each theme's own settings
            json themes = json::array();
            for (const Config::theme_t& t : m.themes)
                themes.push_back({ { "tabs", t.tabs }, { "icons_only", t.iconsOnly }, { "main", t.main }, { "accent", t.accent },
                    { "accent_rgb", t.accentRgb }, { "opacity", t.opacity }, { "blur", t.blur }, { "blur_strength", t.blurStrength },
                    { "stars", t.stars }, { "star_density", t.starDensity }, { "star_speed", t.starSpeed }, { "rays", t.rays },
                    { "lights", t.lights }, { "tab_sweep", t.tabSweep }, { "card_sheen", t.cardSheen }, { "reduced_motion", t.reducedMotion },
                    { "star_size", t.starSize }, { "star_twinkle", t.starTwinkle }, { "star_white", t.starWhite },
                    { "shooting_stars", t.shootingStars }, { "shooting_rate", t.shootingRate }, { "ray_count", t.rayCount },
                    { "ray_strength", t.rayStrength }, { "ray_speed", t.raySpeed }, { "ray_width", t.rayWidth }, { "ray_source", t.raySource },
                    { "ray_glow", t.rayGlow }, { "ray_dust", t.rayDust }, { "lights_strength", t.lightsStrength },
                    { "lights_speed", t.lightsSpeed } });
            root["themes"] = themes;
            root["reapply_times"] = m.reapplyTimes;
            root["card_pictures"] = m.cardPicture;
            root["card_text"] = m.cardText;

            const Config::profile_t& p = m.profile;
            root["profile"] = {
                { "enabled", p.enabled },
                { "competitive", p.competitive }, { "competitive_rank", p.competitiveRank }, { "competitive_wins", p.competitiveWins },
                { "wingman", p.wingman }, { "wingman_rank", p.wingmanRank }, { "wingman_wins", p.wingmanWins },
                { "premier", p.premier }, { "premier_rating", p.premierRating }, { "premier_wins", p.premierWins },
                { "level", p.level }, { "xp_level", p.xpLevel }, { "xp", p.xp },
                { "commends", p.commends }, { "friendly", p.friendly }, { "teacher", p.teacher }, { "leader", p.leader },
                { "week_streak", p.weekStreak }, { "xp_trail", p.xpTrail },
                { "medals", p.medals }, { "medal_list", p.medalList },
            };

            std::ofstream file(GetMenuSettingsPath(), std::ios::trunc);
            if (!file)
                return false;

            file << root.dump(4, ' ', false, json::error_handler_t::replace);
            return true;
        }

        static bool LoadMenuSettings()
        {
            std::ifstream file(GetMenuSettingsPath());
            if (!file)
                return false;

            json root;
            try
            {
                file >> root;
            }
            catch (...)
            {
                return false;
            }

            if (!root.is_object())
                return false;

            // A value of the wrong type throws: keep the settings as they were then (read into a copy).
            try
            {
                Config::menu_t loaded = Config::menu;
                ReadMenuSettings(root, loaded);
                Config::menu = std::move(loaded);
                return true;
            }
            catch (...)
            {
                return false;
            }
        }

        // The Themes tab: "themes" (each theme's own settings), or - a menu.json from before the themes - the old global keys
        // moved over: the accent / tabs to Lootline, the aurora_* ones (and the old Settings -> Advanced background) to Aurora.
        static void ReadThemes(const json& root, Config::menu_t& m)
        {
            for (int i = 0; i < Config::THEME_COUNT; ++i)
                m.themes[i] = Config::DefaultTheme(i);

            const auto read = [](const json& j, Config::theme_t& t)
            {
                const Config::theme_t d = t;
                t.tabs = std::clamp(j.value("tabs", d.tabs), 0, 2);
                t.iconsOnly = j.value("icons_only", d.iconsOnly);
                t.main = j.value("main", d.main) & 0xFFFFFF;
                t.accent = j.value("accent", d.accent) & 0xFFFFFF;
                t.accentRgb = j.value("accent_rgb", d.accentRgb);
                t.opacity = std::clamp(j.value("opacity", d.opacity), 40, 100);
                t.blur = j.value("blur", d.blur);
                t.blurStrength = std::clamp(j.value("blur_strength", d.blurStrength), 1, 4);
                t.stars = j.value("stars", d.stars);
                t.starDensity = std::clamp(j.value("star_density", d.starDensity), 0, 100);
                t.starSpeed = std::clamp(j.value("star_speed", d.starSpeed), 0.05f, 5.0f);
                t.rays = j.value("rays", d.rays);
                t.lights = j.value("lights", d.lights);
                t.tabSweep = j.value("tab_sweep", d.tabSweep);
                t.cardSheen = j.value("card_sheen", d.cardSheen);
                t.reducedMotion = j.value("reduced_motion", d.reducedMotion);
                t.starSize = std::clamp(j.value("star_size", d.starSize), 0.4f, 2.5f);
                t.starTwinkle = std::clamp(j.value("star_twinkle", d.starTwinkle), 0.0f, 2.0f);
                t.starWhite = std::clamp(j.value("star_white", d.starWhite), 0.0f, 1.0f);
                t.shootingStars = j.value("shooting_stars", d.shootingStars);
                t.shootingRate = std::clamp(j.value("shooting_rate", d.shootingRate), 0.2f, 5.0f);
                t.rayCount = std::clamp(j.value("ray_count", d.rayCount), 1, 9);
                t.rayStrength = std::clamp(j.value("ray_strength", d.rayStrength), 0.2f, 3.0f);
                t.raySpeed = std::clamp(j.value("ray_speed", d.raySpeed), 0.0f, 3.0f);
                t.rayWidth = std::clamp(j.value("ray_width", d.rayWidth), 0.4f, 2.5f);
                t.raySource = std::clamp(j.value("ray_source", d.raySource), 0, 2);
                t.rayGlow = j.value("ray_glow", d.rayGlow);
                t.rayDust = j.value("ray_dust", d.rayDust);
                t.lightsStrength = std::clamp(j.value("lights_strength", d.lightsStrength), 0.2f, 3.0f);
                t.lightsSpeed = std::clamp(j.value("lights_speed", d.lightsSpeed), 0.0f, 3.0f);
            };

            if (const auto themes = root.find("themes"); themes != root.end() && themes->is_array())
            {
                for (int i = 0; i < Config::THEME_COUNT && i < static_cast<int>(themes->size()); ++i)
                    if ((*themes)[i].is_object())
                        read((*themes)[i], m.themes[i]);
                return;
            }

            // the old keys (before 2026-11-05): each one where it was
            json lootline = json::object();
            const auto copy = [&](json& to, const char* from, const char* key)
            {
                if (const auto it = root.find(from); it != root.end())
                    to[key] = *it;
            };
            copy(lootline, "lootline_tabs", "tabs");
            copy(lootline, "side_icons_only", "icons_only");
            copy(lootline, "accent_color", "accent");
            copy(lootline, "accent_rgb", "accent_rgb");
            read(lootline, m.themes[0]);

            json aurora = json::object();
            copy(aurora, "aurora_tabs", "tabs");
            copy(aurora, "side_icons_only", "icons_only");
            for (const char* key : { "main", "accent", "opacity", "stars", "star_density", "star_speed", "rays", "lights", "tab_sweep",
                "card_sheen", "reduced_motion", "star_size", "star_twinkle", "star_white", "shooting_stars", "shooting_rate", "ray_count",
                "ray_strength", "ray_speed", "ray_width", "ray_source", "ray_glow", "ray_dust", "lights_strength", "lights_speed" })
                copy(aurora, (std::string("aurora_") + key).c_str(), key);
            read(aurora, m.themes[1]);
        }

        static void ReadMenuSettings(const json& root, Config::menu_t& m)
        {
            const Config::menu_t d{};
            m.language    = std::clamp(root.value("language", d.language), 0, 1);
            m.scaleMode   = std::clamp(root.value("scale_mode", d.scaleMode), 0, 1);
            m.uiScale     = std::clamp(root.value("ui_scale", d.uiScale), 0.5f, 2.0f);
            m.fontScale   = std::clamp(root.value("font_scale", d.fontScale), 0.7f, 1.5f);
            m.width       = std::clamp(root.value("width", d.width), 640.0f, 1800.0f);
            m.height      = std::clamp(root.value("height", d.height), 380.0f, 1200.0f);
            m.animations  = root.value("animations", d.animations);
            m.animSpeed   = std::clamp(root.value("anim_speed", d.animSpeed), 0.05f, 1.0f);
            m.menuKey     = std::clamp(root.value("menu_key", d.menuKey), 1, 0xFE);
            m.stretchMode = std::clamp(root.value("stretch_mode", d.stretchMode), 0, 2);
            m.randomGuns       = root.value("random_guns", d.randomGuns);
            m.randomStickers   = root.value("random_stickers", d.randomStickers);
            m.randomCharms     = root.value("random_charms", d.randomCharms);
            m.randomKnife      = root.value("random_knife", d.randomKnife);
            m.randomGloves     = root.value("random_gloves", d.randomGloves);
            m.randomAgent      = root.value("random_agent", d.randomAgent);
            m.randomMusicKit   = root.value("random_music_kit", d.randomMusicKit);
            m.randomEveryRound = root.value("random_every_round", d.randomEveryRound);
            m.autoLoadConfig   = root.value("auto_load_config", d.autoLoadConfig);
            m.notifications    = root.value("notifications", d.notifications);
            m.skinSort         = std::clamp(root.value("skin_sort", d.skinSort), 0, 2);
            m.viewmodelEnabled = root.value("viewmodel_enabled", d.viewmodelEnabled);
            m.viewmodelFov     = std::clamp(root.value("viewmodel_fov", d.viewmodelFov), 40.0f, 130.0f);
            m.viewmodelX       = std::clamp(root.value("viewmodel_x", d.viewmodelX), -10.0f, 10.0f);
            m.aspectRatioOn    = root.value("aspect_ratio_on", d.aspectRatioOn);
            m.aspectRatio      = std::clamp(root.value("aspect_ratio", d.aspectRatio), 0.5f, 3.0f);
            m.weatherOn        = root.value("weather_on", d.weatherOn);
            m.weatherType      = std::clamp(root.value("weather_type", d.weatherType), 0, 10);
            m.weatherDensity   = std::clamp(root.value("weather_density", d.weatherDensity), 1, 3);
            m.weatherAmount    = std::clamp(root.value("weather_amount", d.weatherAmount), 1, 6);
            m.skyLightingToo   = root.value("sky_lighting_too", d.skyLightingToo);
            m.charmGlowOn      = root.value("charm_glow_on", d.charmGlowOn);
            m.charmGlowColour  = root.value("charm_glow_colour", d.charmGlowColour) & 0xFFFFFF;
            m.charmGlowBrightness = std::clamp(root.value("charm_glow_brightness", d.charmGlowBrightness), 10, 100);
            m.charmGlowRainbow = root.value("charm_glow_rainbow", d.charmGlowRainbow);
            m.charmGlowPulse   = root.value("charm_glow_pulse", d.charmGlowPulse);
            m.weatherHeight    = std::clamp(root.value("weather_height", d.weatherHeight), -100.0f, 300.0f);
            m.weatherSpread    = std::clamp(root.value("weather_spread", d.weatherSpread), 0.5f, 2.0f);
            m.weatherCap       = std::clamp(root.value("weather_cap", d.weatherCap), 8, 160);
            m.weatherBurstRate = std::clamp(root.value("weather_burst_rate", d.weatherBurstRate), 0.25f, 4.0f);
            m.killEffectRandom = root.value("kill_effect_random", d.killEffectRandom);
            m.killEffectHeight = std::clamp(root.value("kill_effect_height", d.killEffectHeight), 0.0f, 90.0f);
            m.killEffectSeconds = std::clamp(root.value("kill_effect_seconds", d.killEffectSeconds), 1.0f, 12.0f);
            m.hitPitch         = std::clamp(root.value("hit_pitch", d.hitPitch), 0.5f, 2.0f);
            m.killPitch        = std::clamp(root.value("kill_pitch", d.killPitch), 0.5f, 2.0f);
            m.headshotSoundOn  = root.value("headshot_sound_on", d.headshotSoundOn);
            m.headshotSound    = std::clamp(root.value("headshot_sound", d.headshotSound), 0, 8);
            m.killStreakPitch  = root.value("kill_streak_pitch", d.killStreakPitch);
            m.nameRandomOrder  = root.value("name_random_order", d.nameRandomOrder);
            m.killFlashOn      = root.value("kill_flash_on", d.killFlashOn);
            m.killFlashColour  = root.value("kill_flash_colour", d.killFlashColour) & 0xFFFFFF;
            m.killFlashStrength = std::clamp(root.value("kill_flash_strength", d.killFlashStrength), 5, 100);
            m.killFlashSeconds = std::clamp(root.value("kill_flash_seconds", d.killFlashSeconds), 0.15f, 3.0f);
            m.killFlashStyle   = std::clamp(root.value("kill_flash_style", d.killFlashStyle), 0, 1);
            m.blackFlash       = root.value("black_flash", d.blackFlash);
            m.smokeColourOn    = root.value("smoke_colour_on", d.smokeColourOn);
            m.smokeColour      = root.value("smoke_colour", d.smokeColour) & 0xFFFFFF;
            m.smokeRandom      = root.value("smoke_random", d.smokeRandom);
            m.frostOn          = root.value("frost_on", d.frostOn);
            m.frostAmount      = std::clamp(root.value("frost_amount", d.frostAmount), 0.0f, 1.0f);
            m.frostWho         = std::clamp(root.value("frost_who", d.frostWho), 0, 3);
            m.wetOn            = root.value("wet_on", d.wetOn);
            m.wetness          = std::clamp(root.value("wetness", d.wetness), 0.0f, 1.0f);
            m.wetRain          = std::clamp(root.value("wet_rain", d.wetRain), 0.0f, 1.0f);
            m.wetRipples       = std::clamp(root.value("wet_ripples", d.wetRipples), 0.0f, 1.0f);
            m.wetRippleDirection = std::clamp(root.value("wet_ripple_direction", d.wetRippleDirection), 0.0f, 360.0f);
            m.wetDrying        = std::clamp(root.value("wet_drying", d.wetDrying), 0.0f, 1.0f);
            m.wetRoofs         = root.value("wet_roofs", d.wetRoofs);
            m.wetPlayers       = root.value("wet_players", d.wetPlayers);
            m.frostMelt        = root.value("frost_melt", d.frostMelt);
            m.frostIceHits     = root.value("frost_ice_hits", d.frostIceHits);
            m.frostHealth      = root.value("frost_health", d.frostHealth);
            m.frostPulse       = root.value("frost_pulse", d.frostPulse);
            m.frostKills       = root.value("frost_kills", d.frostKills);
            m.frostMenuAgent   = root.value("frost_menu_agent", d.frostMenuAgent);
            m.frostWeapons.clear();
            if (const auto list = root.find("frost_weapons"); list != root.end() && list->is_array())
                for (const auto& v : *list)
                    if (v.is_number_integer() && m.frostWeapons.size() < 64)
                        m.frostWeapons.push_back(v.get<int>());
            m.onlineOn         = root.value("online_see", d.onlineOn);
            m.onlineBots       = root.value("online_bots", d.onlineBots);
            m.rainDarken       = std::clamp(root.value("rain_darken", d.rainDarken), 0.0f, 0.7f);
            m.skyColourOn      = root.value("sky_colour_on", d.skyColourOn);
            m.skyColour        = root.value("sky_colour", d.skyColour) & 0xFFFFFF;
            m.skyBrightness    = std::clamp(root.value("sky_brightness", d.skyBrightness), 0.0f, 4.0f);
            m.brightnessOn     = root.value("brightness_on", d.brightnessOn);
            m.skyBoxOn         = root.value("sky_box_on", d.skyBoxOn);
            m.skyBox           = std::clamp(root.value("sky_box", d.skyBox), 0, 63);
            m.fogOn            = root.value("fog_on", d.fogOn);
            m.fogThickness     = std::clamp(root.value("fog_thickness", d.fogThickness), 0, 100);
            m.fogDistance      = std::clamp(root.value("fog_distance", d.fogDistance), 0, 100);
            m.fogColourOn      = root.value("fog_colour_on", d.fogColourOn);
            m.fogColour        = root.value("fog_colour", d.fogColour) & 0xFFFFFF;
            m.tracersOn        = root.value("tracers_on", d.tracersOn);
            m.tracerColour     = root.value("tracer_colour", d.tracerColour) & 0xFFFFFF;
            m.tracerRainbow    = root.value("tracer_rainbow", d.tracerRainbow);
            m.tracerWidth      = std::clamp(root.value("tracer_width", d.tracerWidth), 1.0f, 8.0f);
            m.tracerSeconds    = std::clamp(root.value("tracer_seconds", d.tracerSeconds), 0.2f, 5.0f);
            m.tracerGlow       = root.value("tracer_glow", d.tracerGlow);
            m.tracerImpacts    = root.value("tracer_impacts", d.tracerImpacts);
            m.tracerFromGun    = root.value("tracer_from_gun", d.tracerFromGun);
            m.damageNumbersOn  = root.value("damage_numbers_on", d.damageNumbersOn);
            m.damageColour     = root.value("damage_colour", d.damageColour) & 0xFFFFFF;
            m.damageSize       = std::clamp(root.value("damage_size", d.damageSize), 0.6f, 2.5f);
            m.damageHeadshotGold = root.value("damage_headshot_gold", d.damageHeadshotGold);
            m.celebrateRoundWin = root.value("celebrate_round_win", d.celebrateRoundWin);
            m.celebrateMvp     = root.value("celebrate_mvp", d.celebrateMvp);
            m.celebrateEffect  = std::clamp(root.value("celebrate_effect", d.celebrateEffect), 0, 11);
            m.celebrateRoundLoss = root.value("celebrate_round_loss", d.celebrateRoundLoss);
            m.celebrateLoseEffect = std::clamp(root.value("celebrate_lose_effect", d.celebrateLoseEffect), 0, 11);
            m.ragdollOn        = root.value("ragdoll_on", d.ragdollOn);
            m.ragdollMode      = std::clamp(root.value("ragdoll_mode", d.ragdollMode), 0, 4);
            m.ragdollGravity   = std::clamp(root.value("ragdoll_gravity", d.ragdollGravity), -2.0f, 5.0f);
            m.ragdollPush      = std::clamp(root.value("ragdoll_push", d.ragdollPush), 0.0f, 20.0f);
            m.chameleonSeconds = std::clamp(root.value("chameleon_seconds", d.chameleonSeconds), 3.0f, 30.0f);
            m.brightness       = std::clamp(root.value("brightness", d.brightness), 0.02f, 4.0f);
            m.playerModelOn    = root.value("player_model_on", d.playerModelOn);
            m.playerModel      = root.value("player_model", d.playerModel);
            m.previewSpin      = root.value("preview_spin", d.previewSpin);
            m.preview3d        = root.value("preview_3d", d.preview3d);
            m.approvedModels.clear();
            if (const auto approved = root.find("approved_models"); approved != root.end() && approved->is_array())
                for (const auto& path : *approved)
                    if (path.is_string() && m.approvedModels.size() < 1000)
                        m.approvedModels.push_back(path.get<std::string>());
            m.gloveLook        = std::clamp(root.value("glove_look", d.gloveLook), 0, 3);
            m.gloveColour      = root.value("glove_colour", d.gloveColour) & 0xFFFFFF;
            m.gloveRainbow     = root.value("glove_rainbow", d.gloveRainbow);
            m.sleeveLook       = std::clamp(root.value("sleeve_look", d.sleeveLook), 0, 3);
            m.sleeveColour     = root.value("sleeve_colour", d.sleeveColour) & 0xFFFFFF;
            m.sleeveRainbow    = root.value("sleeve_rainbow", d.sleeveRainbow);
            m.pictureBackgroundOn = root.value("picture_bg_on", d.pictureBackgroundOn);
            m.pictureBackground = root.value("picture_bg", d.pictureBackground);
            m.hitSoundOn       = root.value("hit_sound_on", d.hitSoundOn);
            m.hitSound         = std::clamp(root.value("hit_sound", d.hitSound), 0, 8);
            m.killSoundOn      = root.value("kill_sound_on", d.killSoundOn);
            m.killSound        = std::clamp(root.value("kill_sound", d.killSound), 0, 8);
            m.effectVolume     = std::clamp(root.value("effect_volume", d.effectVolume), 0, 100);
            m.killEffectOn     = root.value("kill_effect_on", d.killEffectOn);
            m.killEffect       = std::clamp(root.value("kill_effect", d.killEffect), 0, 9);
            m.killHeadshotOnly = root.value("kill_headshot_only", d.killHeadshotOnly);
            m.nameChanger      = root.value("name_changer", d.nameChanger);
            m.customName       = root.value("custom_name", d.customName);
            m.nameAnimation    = std::clamp(root.value("name_animation", d.nameAnimation), 0, 3);
            m.nameInterval     = std::clamp(root.value("name_interval", d.nameInterval), 0.1f, 10.0f);
            m.nameList.clear();

            if (const auto list = root.find("name_list"); list != root.end() && list->is_array())
                for (const auto& name : *list)
                    if (name.is_string() && m.nameList.size() < 12)
                        m.nameList.push_back(name.get<std::string>());

            // the old Cycle: "one|two|three" in the name itself
            if (m.nameList.empty() && m.customName.find('|') != std::string::npos)
            {
                std::size_t start = 0;

                for (std::size_t bar = m.customName.find('|'); ; bar = m.customName.find('|', start))
                {
                    std::string part = m.customName.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
                    if (!part.empty() && m.nameList.size() < 12)
                        m.nameList.push_back(part);
                    if (bar == std::string::npos)
                        break;
                    start = bar + 1;
                }
            }
            m.viewmodelY       = std::clamp(root.value("viewmodel_y", d.viewmodelY), -10.0f, 10.0f);
            m.viewmodelZ       = std::clamp(root.value("viewmodel_z", d.viewmodelZ), -10.0f, 10.0f);
            m.bhop             = root.value("bhop", d.bhop);
            m.jumpbug          = root.value("jumpbug", d.jumpbug);
            m.musicVolume      = std::clamp(root.value("music_volume", d.musicVolume), 0, 100);
            m.jumpbugKey       = std::clamp(root.value("jumpbug_key", d.jumpbugKey), 0, 0xFE);
            m.fovChanger       = root.value("fov_changer", d.fovChanger);
            m.bhopKey          = std::clamp(root.value("bhop_key", d.bhopKey), 0, 255);
            m.fovKey           = std::clamp(root.value("fov_key", d.fovKey), 0, 255);
            m.reapplyKey       = std::clamp(root.value("reapply_key", d.reapplyKey), 0, 255);
            m.fov              = std::clamp(root.value("fov", d.fov), 60.0f, 150.0f);
            m.speedHud         = root.value("speed_meter", d.speedHud);   // new key: Lootline's old menu.json had "speed_hud" on
            m.sniperCrosshair  = root.value("sniper_crosshair", d.sniperCrosshair);
            m.showTips         = root.value("show_tips", d.showTips);
            m.upgraderSounds   = root.value("upgrader_sounds", d.upgraderSounds);
            m.reapplyOnSpawn   = root.value("reapply_on_spawn", d.reapplyOnSpawn);
            m.patchCameraFix   = root.value("patch_camera_fix", d.patchCameraFix);
            m.autoStrafe       = root.value("auto_strafe", d.autoStrafe);
            m.shuffleEveryRound = root.value("shuffle_every_round", d.shuffleEveryRound);
            m.localSpray       = root.value("local_spray", d.localSpray);
            m.scoreboardPin    = root.value("scoreboard_pin", d.scoreboardPin);
            m.armoryLootline   = root.value("armory_lootline", d.armoryLootline);
            m.menuStyle        = std::clamp(root.value("menu_style", d.menuStyle), 0, Config::THEME_COUNT - 1);
            ReadThemes(root, m);
            m.currency         = std::max(0, root.value("currency", d.currency));
            m.cs2Prices        = root.value("cs2_prices", d.cs2Prices);
            m.cs2PriceTotal    = root.value("cs2_price_total", d.cs2PriceTotal);
            m.buyKeysLootline  = root.value("buy_keys_lootline", d.buyKeysLootline);
            m.chatDrops        = root.value("chat_drops", d.chatDrops);

            // the reapply times after a spawn: 0 - 60 s each, at most 8 (none = the switch alone does nothing)
            if (const auto times = root.find("reapply_times"); times != root.end() && times->is_array())
            {
                m.reapplyTimes.clear();

                for (const auto& time : *times)
                    if (time.is_number() && m.reapplyTimes.size() < 8)
                        m.reapplyTimes.push_back(std::clamp(time.get<float>(), 0.0f, 60.0f));
            }

            // the cards' picture / text size per tab (0.6 - 2)
            const auto readSizes = [&](const char* key, std::array<float, 4>& sizes)
            {
                if (const auto values = root.find(key); values != root.end() && values->is_array())
                    for (std::size_t i = 0; i < sizes.size() && i < values->size(); ++i)
                        if ((*values)[i].is_number())
                            sizes[i] = std::clamp((*values)[i].get<float>(), 0.6f, 2.0f);
            };

            readSizes("card_pictures", m.cardPicture);
            readSizes("card_text", m.cardText);

            m.palettes.clear();
            if (const auto palettes = root.find("palettes"); palettes != root.end() && palettes->is_array())
            {
                for (const auto& entry : *palettes)
                {
                    if (!entry.is_array() || entry.size() < 4 || m.palettes.size() >= 24)
                        continue;

                    Config::palette_t p;
                    p.mode = std::clamp(entry[0].get<int>(), 0, 4);
                    p.a = entry[1].get<std::uint32_t>();
                    p.b = entry[2].get<std::uint32_t>();
                    p.c = entry[3].get<std::uint32_t>();
                    m.palettes.push_back(p);
                }
            }

            m.recentSkins.clear();
            if (const auto recent = root.find("recent_skins"); recent != root.end() && recent->is_array())
            {
                for (const auto& entry : *recent)
                {
                    if (!entry.is_object() || m.recentSkins.size() >= 6)
                        continue;

                    Config::recent_skin_t item;
                    item.definitionIndex = entry.value("definition_index", static_cast<std::uint16_t>(0));
                    item.paintKit = entry.value("paint_kit", 0);

                    if (item.definitionIndex != 0 && item.paintKit > 0)
                        m.recentSkins.push_back(item);
                }
            }

            // the Profile tab
            if (const auto profile = root.find("profile"); profile != root.end() && profile->is_object())
            {
                const Config::profile_t pd{};
                Config::profile_t& p = m.profile;
                const json& v = *profile;
                p.enabled         = v.value("enabled", pd.enabled);
                p.competitive     = v.value("competitive", pd.competitive);
                p.competitiveRank = std::clamp(v.value("competitive_rank", pd.competitiveRank), 0, 18);
                p.competitiveWins = std::clamp(v.value("competitive_wins", pd.competitiveWins), 0, 100000);
                p.wingman         = v.value("wingman", pd.wingman);
                p.wingmanRank     = std::clamp(v.value("wingman_rank", pd.wingmanRank), 0, 18);
                p.wingmanWins     = std::clamp(v.value("wingman_wins", pd.wingmanWins), 0, 100000);
                p.premier         = v.value("premier", pd.premier);
                p.premierRating   = std::clamp(v.value("premier_rating", pd.premierRating), 0, 99999);
                p.premierWins     = std::clamp(v.value("premier_wins", pd.premierWins), 0, 100000);
                p.level           = v.value("level", pd.level);
                p.xpLevel         = std::clamp(v.value("xp_level", pd.xpLevel), 1, 40);
                p.xp              = std::clamp(v.value("xp", pd.xp), 0, 4999);
                p.commends        = v.value("commends", pd.commends);
                p.friendly        = std::clamp(v.value("friendly", pd.friendly), 0, 999999);
                p.teacher         = std::clamp(v.value("teacher", pd.teacher), 0, 999999);
                p.leader          = std::clamp(v.value("leader", pd.leader), 0, 999999);
                p.weekStreak      = v.value("week_streak", pd.weekStreak);
                p.xpTrail         = std::clamp(v.value("xp_trail", pd.xpTrail), 0, 1000);
                p.medals          = v.value("medals", pd.medals);
                p.medalList.clear();

                if (const auto medals = v.find("medal_list"); medals != v.end() && medals->is_array())
                    for (const json& medal : *medals)
                        if (medal.is_number_integer() && medal.get<int>() > 0 && p.medalList.size() < 16)
                            p.medalList.push_back(medal.get<int>());
            }
        }

        // ── Share codes: the whole skin setup as one line of text ("CHAD1-" + base64 JSON) ──────────────
        static std::string ExportShareCode()
        {
            return std::string(SHARE_CODE_PREFIX) + Base64Encode(Serialize(Config::skins).dump(-1, ' ', false, json::error_handler_t::replace));
        }

        // Replaces the current skins with the ones in the code. False if it isn't a valid Chadware code.
        static bool ImportShareCode(std::string code)
        {
            code.erase(std::remove_if(code.begin(), code.end(), [](unsigned char c) { return std::isspace(c) != 0; }), code.end());

            if (code.rfind(SHARE_CODE_PREFIX, 0) != 0)
                return false;

            std::string text;

            if (!Base64Decode(code.substr(std::strlen(SHARE_CODE_PREFIX)), text))
                return false;

            // Someone else's code: anything can be in it. A wrong value type throws — refuse the code instead.
            try
            {
                const json root = json::parse(text);

                if (!root.is_object())
                    return false;

                Config::skins_t parsed{};
                Deserialize(root, parsed);
                Config::skins = std::move(parsed);
                return true;
            }
            catch (...)
            {
                return false;
            }
        }

        static bool Delete(const std::string& configName)
        {
            std::error_code ec;
            return std::filesystem::remove(GetConfigPath(configName), ec) && !ec;
        }

        static std::vector<std::string> ListConfigs()
        {
            std::vector<std::string> result;
            const auto folder = GetConfigDirectory();

            std::error_code ec;
            for (const auto& entry : std::filesystem::directory_iterator(folder, ec))
            {
                if (ec)
                    break;

                if (!entry.is_regular_file())
                    continue;

                const auto path = entry.path();
                if (path.extension() == ".json")
                    result.emplace_back(PathUtf8(path.stem()));   // UTF-8, like everything ImGui shows
            }

            std::sort(result.begin(), result.end());
            return result;
        }

    private:
        static constexpr const char* SHARE_CODE_PREFIX = "CHAD1-";

        static std::string Base64Encode(const std::string& input)
        {
            static constexpr char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

            std::string out;
            out.reserve((input.size() + 2) / 3 * 4);

            std::uint32_t buffer = 0;
            int bits = 0;

            for (const unsigned char c : input)
            {
                buffer = (buffer << 8) | c;
                bits += 8;

                while (bits >= 6)
                {
                    bits -= 6;
                    out.push_back(table[(buffer >> bits) & 0x3F]);
                }
            }

            if (bits > 0)
                out.push_back(table[(buffer << (6 - bits)) & 0x3F]);

            while (out.size() % 4 != 0)
                out.push_back('=');

            return out;
        }

        static bool Base64Decode(const std::string& input, std::string& out)
        {
            out.clear();
            std::uint32_t buffer = 0;
            int bits = 0;

            for (const char c : input)
            {
                int value;

                if (c >= 'A' && c <= 'Z') value = c - 'A';
                else if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
                else if (c >= '0' && c <= '9') value = c - '0' + 52;
                else if (c == '+') value = 62;
                else if (c == '/') value = 63;
                else if (c == '=') break;
                else return false;

                buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
                bits += 6;

                if (bits >= 8)
                {
                    bits -= 8;
                    out.push_back(static_cast<char>((buffer >> bits) & 0xFF));
                }
            }

            return !out.empty();
        }

        static std::filesystem::path GetConfigPath(const std::string& name)
        {
            return GetConfigDirectory() / Utf8Path(name + ".json");
        }

        static json Serialize(const Config::skin_sticker_t& value)
        {
            return json{
                { "enabled", value.enabled },
                { "kit", value.kit },
                { "wear", value.wear },
                { "scale", value.scale },
                { "rotation", value.rotation },
                { "offset_x", value.offsetX },
                { "offset_y", value.offsetY }
            };
        }

        static void Deserialize(const json& value, Config::skin_sticker_t& target)
        {
            if (!value.is_object())
                return;

            target.enabled = value.value("enabled", target.enabled);
            target.kit = value.value("kit", target.kit);
            target.wear = value.value("wear", target.wear);
            target.scale = value.value("scale", target.scale);
            target.rotation = value.value("rotation", target.rotation);
            target.offsetX = std::clamp(value.value("offset_x", target.offsetX), -0.5f, 0.5f);
            target.offsetY = std::clamp(value.value("offset_y", target.offsetY), -0.5f, 0.5f);
        }

        static json Serialize(const Config::skin_keychain_t& value)
        {
            return json{
                { "enabled", value.enabled },
                { "id", value.id },
                { "seed", value.seed },
                { "sticker", value.sticker },
                { "offset_x", value.offsetX },
                { "offset_y", value.offsetY },
                { "offset_z", value.offsetZ }
            };
        }

        static void Deserialize(const json& value, Config::skin_keychain_t& target)
        {
            if (!value.is_object())
                return;

            target.enabled = value.value("enabled", target.enabled);
            target.id = value.value("id", target.id);
            target.seed = value.value("seed", target.seed);
            target.sticker = value.value("sticker", target.sticker);
            target.offsetX = value.value("offset_x", target.offsetX);
            target.offsetY = value.value("offset_y", target.offsetY);
            target.offsetZ = value.value("offset_z", target.offsetZ);
        }

        static json Serialize(const Config::item_skin_t& value)
        {
            json stickers = json::array();
            for (const auto& sticker : value.stickers)
                stickers.push_back(Serialize(sticker));

            return json{
                { "enabled", value.enabled },
                { "paint_kit", value.paintKit },
                { "seed", value.seed },
                { "wear", value.wear },
                { "stattrak_enabled", value.statTrakEnabled },
                { "stattrak_real", value.statTrakReal },
                { "stattrak_kills", value.statTrakKills },
                { "souvenir", value.souvenir },
                { "custom_name", value.customName },
                { "stickers", stickers },
                { "keychain", Serialize(value.keychain) }
            };
        }

        static void Deserialize(const json& value, Config::item_skin_t& target)
        {
            if (!value.is_object())
                return;

            target.enabled = value.value("enabled", target.enabled);
            target.statTrakReal = value.value("stattrak_real", target.statTrakReal);
            target.paintKit = value.value("paint_kit", target.paintKit);
            target.seed = value.value("seed", target.seed);
            target.wear = value.value("wear", target.wear);
            target.statTrakEnabled = value.value("stattrak_enabled", target.statTrakEnabled);
            target.statTrakKills = value.value("stattrak_kills", target.statTrakKills);
            target.souvenir = value.value("souvenir", target.souvenir);
            target.customName = value.value("custom_name", target.customName);

            if (const auto stickers = value.find("stickers"); stickers != value.end() && stickers->is_array())
            {
                const std::size_t count = (std::min)(stickers->size(), target.stickers.size());
                for (std::size_t i = 0; i < count; ++i)
                    Deserialize((*stickers)[i], target.stickers[i]);
            }

            if (const auto keychain = value.find("keychain"); keychain != value.end())
                Deserialize(*keychain, target.keychain);
        }

        // One side's loadout (no "enabled" / music kit - those belong to skins_t).
        static json Serialize(const Config::skin_changer_t& value)
        {
            json weapons = json::array();
            for (const auto& [definitionIndex, skin] : value.weapons)
                weapons.push_back({ { "definition_index", definitionIndex }, { "skin", Serialize(skin) } });

            json knives = json::array();
            for (const auto& [definitionIndex, skin] : value.knives)
                knives.push_back({ { "definition_index", definitionIndex }, { "skin", Serialize(skin) } });

            json gloves = json::array();
            for (const auto& [definitionIndex, skin] : value.gloves)
                gloves.push_back({ { "definition_index", definitionIndex }, { "skin", Serialize(skin) } });

            return json{
                { "weapons", weapons },
                { "knife_definition", value.knifeDefinition },
                { "knives", knives },
                { "glove_definition", value.gloveDefinition },
                { "gloves", gloves },
                { "agent_definition", value.agentDefinition }
            };
        }

        static void Deserialize(const json& value, Config::skin_changer_t& target)
        {
            if (!value.is_object())
                return;

            target.knifeDefinition = value.value("knife_definition", target.knifeDefinition);
            target.gloveDefinition = value.value("glove_definition", target.gloveDefinition);
            target.agentDefinition = value.value("agent_definition", target.agentDefinition);

            LoadSkinMap(value, "weapons", target.weapons, false);
            LoadSkinMap(value, "knives", target.knives, true);
            LoadSkinMap(value, "gloves", target.gloves, false);
        }

        // Layout: the T loadout sits at the top level (same keys as older single-loadout configs, so those
        // still load), the CT loadout under "ct".
        static json Serialize(const Config::skins_t& value)
        {
            json root = Serialize(value.loadouts[Config::TEAM_T]);
            root["enabled"] = value.enabled;
            root["separate_teams"] = true;   // older builds could share one loadout between both sides
            root["music_kit"] = value.musicKit;
            root["ct"] = Serialize(value.loadouts[Config::TEAM_CT]);
            return root;
        }

        static void Deserialize(const json& value, Config::skins_t& target)
        {
            if (!value.is_object())
                return;

            target.enabled = value.value("enabled", target.enabled);
            const bool hadSeparateTeams = value.value("separate_teams", true);
            target.musicKit = (std::max)(0, value.value("music_kit", target.musicKit));

            Config::skin_changer_t& t = target.loadouts[Config::TEAM_T];
            Config::skin_changer_t& ct = target.loadouts[Config::TEAM_CT];

            t = Config::skin_changer_t{};
            Deserialize(value, t);

            if (t.agentDefinition == 0)
            {
                const std::uint16_t legacyT = value.value("terrorist_agent_definition", static_cast<std::uint16_t>(0));
                const std::uint16_t legacyCt = value.value("counter_terrorist_agent_definition", static_cast<std::uint16_t>(0));
                t.agentDefinition = legacyT != 0 ? legacyT : legacyCt;
            }

            if (const auto ctValue = value.find("ct"); hadSeparateTeams && ctValue != value.end() && ctValue->is_object())
            {
                ct = Config::skin_changer_t{};
                Deserialize(*ctValue, ct);
            }
            else
            {
                // Older config (one loadout for both sides): CT starts as a copy of T. The single agent is kept on
                // both; the agent changer only applies it on the side it belongs to.
                const std::uint16_t ctAgent = ctValue != value.end() && ctValue->is_object()
                    ? ctValue->value("agent_definition", t.agentDefinition)
                    : t.agentDefinition;
                ct = t;
                ct.agentDefinition = ctAgent;
            }
        }

        static void LoadSkinMap(const json& root, const char* key, std::unordered_map<std::uint16_t, Config::item_skin_t>& output, bool knivesOnly)
        {
            output.clear();
            const auto list = root.find(key);
            if (list == root.end() || !list->is_array())
                return;

            for (const auto& entry : *list)
            {
                if (!entry.is_object())
                    continue;

                const std::uint16_t definitionIndex = entry.value("definition_index", static_cast<std::uint16_t>(0));
                if (definitionIndex == 0 || (knivesOnly && definitionIndex < 500))
                    continue;

                const auto skin = entry.find("skin");
                if (skin == entry.end())
                    continue;

                Config::item_skin_t parsed;
                Deserialize(*skin, parsed);
                output[definitionIndex] = std::move(parsed);
            }
        }
    };
}
