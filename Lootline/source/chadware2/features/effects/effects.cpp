#include "effects.h"

#include <Windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <tuple>
#include <vector>

#include "../world/world.h"
#include "../unboxer/unboxer.h"
#include "../../config/config.h"
#include "../../config/configmanager.h"
#include "../../../../external/imgui/imgui.h"

#pragma comment(lib, "winmm.lib")

namespace
{
    // CS2 sound events its own scripts play (so they exist): SOUND_NAMES 4 - 7
    constexpr const char* CS2_SOUNDS[] = { "ItemRevealRarityAncient", "UI.XP.Star.Full", "container_weapon_ticker", "UIPanorama.gift_claim" };
    constexpr int OWN_SOUNDS = 4;      // Click, Ding, Pop, Bell: made here
    constexpr int OWN_FILE = 8;        // "My own .wav"

    // Fireworks and the 9 after Coal dust: CS2's pet photo booth effects (the photo_solo_ ones: one subject)
    constexpr const char* EFFECTS[] = { "particles/explosions_fx/explosion_basic.vpcf", "particles/pet_photo/sparks/photo_sparks.vpcf",
        "particles/explosions_fx/explosion_hegrenade_snow.vpcf", "particles/inferno_fx/explosion_molotov_air.vpcf",
        "particles/explosions_fx/bumpmine_detonate.vpcf", "particles/explosions_fx/explosion_flashbang.vpcf",
        "particles/blood_impact/blood_impact_mist_heavy.vpcf", "particles/breakable_fx/balloon_pop.vpcf",
        "particles/critters/chicken/chicken_gone.vpcf", "particles/environment/de_train/train_lightning.vpcf",
        "particles/pet_photo/explosion/photo_solo_explosion.vpcf", "particles/pet_photo/lightning/photo_solo_lightning.vpcf",
        "particles/pet_photo/fire/photo_solo_fire.vpcf", "particles/pet_photo/ufo/photo_solo_ufo.vpcf",
        "particles/pet_photo/lasers/photo_solo_lasers.vpcf", "particles/pet_photo/sparks/photo_solo_sparks.vpcf",
        "particles/pet_photo/confetti/photo_solo_confetti.vpcf", "particles/pet_photo/bubbles/photo_solo_bubbles.vpcf",
        "particles/pet_photo/feathers/photo_solo_feathers.vpcf" };
    static_assert(std::size(EFFECTS) == Effects::EFFECT_COUNT);

    constexpr int RATE = 44100;

    // A 16-bit mono WAV in memory: `seconds` long, each sample from `wave(t)` (-1..1) times `volume`.
    template <typename Wave>
    std::vector<std::uint8_t> MakeWav(float seconds, float volume, Wave&& wave)
    {
        const std::uint32_t samples = static_cast<std::uint32_t>(seconds * RATE);
        const std::uint32_t dataBytes = samples * 2;
        std::vector<std::uint8_t> wav(44 + dataBytes);
        const auto put32 = [&](std::size_t at, std::uint32_t v) { std::memcpy(wav.data() + at, &v, 4); };
        const auto put16 = [&](std::size_t at, std::uint16_t v) { std::memcpy(wav.data() + at, &v, 2); };

        std::memcpy(wav.data(), "RIFF", 4);
        put32(4, 36 + dataBytes);
        std::memcpy(wav.data() + 8, "WAVEfmt ", 8);
        put32(16, 16);
        put16(20, 1);              // PCM
        put16(22, 1);              // mono
        put32(24, RATE);
        put32(28, RATE * 2);
        put16(32, 2);
        put16(34, 16);
        std::memcpy(wav.data() + 36, "data", 4);
        put32(40, dataBytes);

        for (std::uint32_t i = 0; i < samples; ++i)
        {
            const float t = static_cast<float>(i) / RATE;
            const float value = std::clamp(wave(t) * volume, -1.0f, 1.0f);
            put16(44 + i * 2, static_cast<std::uint16_t>(static_cast<std::int16_t>(value * 32000.0f)));
        }

        return wav;
    }

    constexpr float TWO_PI = 6.28318530718f;

    // `pitch` plays it faster and higher (t runs `pitch` times as fast, the sound is that much shorter)
    std::vector<std::uint8_t> MakeOwnSound(int sound, float volume, float pitch)
    {
        const float p = std::clamp(pitch, 0.25f, 4.0f);

        switch (sound)
        {
        case 0:   // click: a short bright tick
            return MakeWav(0.035f / p, volume, [p](float t) { t *= p; return std::sin(TWO_PI * 1800.0f * t) * std::exp(-t * 140.0f); });
        case 1:   // ding: a clear tone with its octave, ringing out
            return MakeWav(0.4f / p, volume, [p](float t) {
                t *= p;
                return (std::sin(TWO_PI * 1320.0f * t) * 0.7f + std::sin(TWO_PI * 2640.0f * t) * 0.3f) * std::exp(-t * 9.0f); });
        case 2:   // pop: a falling blip
            return MakeWav(0.09f / p, volume, [p](float t) {
                t *= p;
                const float frequency = 650.0f - 4200.0f * t;
                return std::sin(TWO_PI * frequency * t) * std::exp(-t * 40.0f); });
        default:  // bell: three partials, a longer ring
            return MakeWav(0.7f / p, volume, [p](float t) {
                t *= p;
                return (std::sin(TWO_PI * 880.0f * t) * 0.55f + std::sin(TWO_PI * 1760.0f * t) * 0.3f + std::sin(TWO_PI * 2650.0f * t) * 0.15f) *
                    std::exp(-t * 5.5f); });
        }
    }

    std::mutex g_mutex;
    std::map<std::tuple<int, int, int>, std::vector<std::uint8_t>> g_made;   // (sound, volume %, pitch %) -> its WAV (PlaySound keeps reading it)
    std::vector<std::uint8_t> g_file[2];                                      // hit.wav / kill.wav as loaded
    std::filesystem::file_time_type g_fileTime[2];
    std::vector<std::uint8_t> g_filePitched[2];                               // ... with its sample rate x pitch
    int g_filePitch[2] = { 0, 0 };

    // %USERPROFILE%\.lootline\hit.wav / kill.wav, re-read when it changed
    const std::vector<std::uint8_t>* OwnFile(bool kill)
    {
        const std::filesystem::path path = internal_config::ConfigManager::GetConfigDirectory().parent_path() / (kill ? "kill.wav" : "hit.wav");
        std::error_code ec;
        const auto time = std::filesystem::last_write_time(path, ec);

        if (ec)
            return nullptr;

        std::vector<std::uint8_t>& data = g_file[kill ? 1 : 0];

        if (data.empty() || time != g_fileTime[kill ? 1 : 0])
        {
            std::ifstream file(path, std::ios::binary);
            data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            g_fileTime[kill ? 1 : 0] = time;
        }

        return data.size() > 44 ? &data : nullptr;
    }

    // your own .wav at another pitch: the same samples, its header's sample rate (and byte rate) x pitch
    const std::vector<std::uint8_t>* Pitched(const std::vector<std::uint8_t>* wav, bool kill, int pitchPercent)
    {
        if (!wav || pitchPercent == 100 || wav->size() < 44 || std::memcmp(wav->data() + 12, "fmt ", 4) != 0)
            return wav;

        std::vector<std::uint8_t>& out = g_filePitched[kill ? 1 : 0];

        if (g_filePitch[kill ? 1 : 0] != pitchPercent || out.size() != wav->size())
        {
            out = *wav;
            std::uint32_t rate = 0, bytes = 0;
            std::memcpy(&rate, out.data() + 24, 4);
            std::memcpy(&bytes, out.data() + 28, 4);
            rate = static_cast<std::uint32_t>(static_cast<std::uint64_t>(rate) * pitchPercent / 100);
            bytes = static_cast<std::uint32_t>(static_cast<std::uint64_t>(bytes) * pitchPercent / 100);
            std::memcpy(out.data() + 24, &rate, 4);
            std::memcpy(out.data() + 28, &bytes, 4);
            g_filePitch[kill ? 1 : 0] = pitchPercent;
        }

        return &out;
    }

    void Play(int sound, bool kill, float pitch = 1.0f)
    {
        sound = std::clamp(sound, 0, Effects::SOUND_COUNT - 1);

        if (sound >= OWN_SOUNDS && sound < OWN_FILE)
        {
            Unboxer::PlayUiSound(CS2_SOUNDS[sound - OWN_SOUNDS]);
            return;
        }

        std::lock_guard lock(g_mutex);
        const std::vector<std::uint8_t>* wav = nullptr;
        const int pitchPercent = static_cast<int>(std::lround(std::clamp(pitch, 0.25f, 4.0f) * 100.0f));

        if (sound == OWN_FILE)
        {
            wav = Pitched(OwnFile(kill), kill, pitchPercent);
        }
        else
        {
            const int volume = std::clamp(Config::menu.effectVolume, 0, 100);
            auto [it, made] = g_made.try_emplace({ sound, volume, pitchPercent });

            if (made)
                it->second = MakeOwnSound(sound, static_cast<float>(volume) / 100.0f, static_cast<float>(pitchPercent) / 100.0f);

            wav = &it->second;
        }

        if (wav)
            PlaySoundA(reinterpret_cast<LPCSTR>(wav->data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
}

namespace
{
    std::atomic<ULONGLONG> g_killFlashAt{ 0 };
    std::atomic<ULONGLONG> g_thunderAt{ 0 };
    std::vector<std::uint8_t> g_thunder;   // made once per volume
    int g_thunderVolume = -1;

    // thunder: a sharp crack, then a low rumble rolling off over ~3 s (brown noise, slowly swelling)
    std::vector<std::uint8_t> MakeThunder(float volume)
    {
        std::uint32_t state = 0x2545F491u;
        float brown = 0.0f;
        return MakeWav(3.2f, volume, [&](float t) {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            const float white = static_cast<float>(state & 0xFFFF) / 32768.0f - 1.0f;
            brown = (brown + 0.02f * white) / 1.02f;
            const float crack = t < 0.08f ? white * (1.0f - t / 0.08f) * 0.6f : 0.0f;
            const float swell = 0.65f + 0.35f * std::sin(t * 5.3f) * std::sin(t * 2.1f + 1.0f);
            const float envelope = std::min(1.0f, t / 0.05f) * std::exp(-t * 1.1f) * swell;
            return crack + brown * 9.0f * envelope;
        });
    }
}

void Effects::Thunder(int delayMs)
{
    g_thunderAt.store(GetTickCount64() + static_cast<ULONGLONG>(std::max(0, delayMs)), std::memory_order_release);
}

void Effects::TestKillFlash()
{
    g_killFlashAt.store(GetTickCount64(), std::memory_order_release);
}

void Effects::DrawOverlay()
{
    const ULONGLONG now = GetTickCount64();

    // a thunder roll that's due
    if (const ULONGLONG at = g_thunderAt.load(std::memory_order_acquire); at != 0 && now >= at)
    {
        g_thunderAt.store(0, std::memory_order_release);
        std::lock_guard lock(g_mutex);
        const int volume = std::clamp(Config::menu.effectVolume, 0, 100);

        if (g_thunder.empty() || g_thunderVolume != volume)
        {
            g_thunder = MakeThunder(static_cast<float>(volume) / 100.0f);
            g_thunderVolume = volume;
        }

        PlaySoundA(reinterpret_cast<LPCSTR>(g_thunder.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }

    // the kill flash: in fast (60 ms), then out over the rest of its time
    const ULONGLONG at = g_killFlashAt.load(std::memory_order_acquire);
    const float seconds = std::clamp(Config::menu.killFlashSeconds, 0.15f, 3.0f);
    const float t = at ? static_cast<float>(now - at) / 1000.0f : 99.0f;

    if (!Config::menu.killFlashOn || t >= seconds)
        return;

    const float in = std::min(1.0f, t / 0.06f);
    const float out = 1.0f - std::max(0.0f, t - 0.06f) / std::max(0.01f, seconds - 0.06f);
    const float alpha = std::clamp(in * out * out, 0.0f, 1.0f) * std::clamp(Config::menu.killFlashStrength, 5, 100) / 100.0f;

    const int rgb = Config::menu.killFlashColour;
    const auto colour = [&](float a) { return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f)); };
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 display = ImGui::GetIO().DisplaySize;

    if (Config::menu.killFlashStyle == 1)
    {
        draw->AddRectFilled(ImVec2(0.0f, 0.0f), display, colour(alpha * 0.6f));   // the whole screen
        return;
    }

    // the edges: four soft bands fading into the middle (a third of the screen deep)
    const ImU32 edge = colour(alpha);
    const ImU32 clear = colour(0.0f);
    const float w = display.x * 0.33f;
    const float h = display.y * 0.33f;
    draw->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(w, display.y), edge, clear, clear, edge);
    draw->AddRectFilledMultiColor(ImVec2(display.x - w, 0.0f), display, clear, edge, edge, clear);
    draw->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(display.x, h), edge, edge, clear, clear);
    draw->AddRectFilledMultiColor(ImVec2(0.0f, display.y - h), display, clear, clear, edge, edge);
}

void Effects::OnHit(bool headshot)
{
    if (headshot && Config::menu.headshotSoundOn)
        Play(Config::menu.headshotSound, false, Config::menu.hitPitch);
    else if (Config::menu.hitSoundOn)
        Play(Config::menu.hitSound, false, Config::menu.hitPitch);
}

void Effects::OnKill(const Vector_t& body, bool headshot)
{
    if (Config::menu.killHeadshotOnly && !headshot)
        return;

    if (Config::menu.killFlashOn)
        g_killFlashAt.store(GetTickCount64(), std::memory_order_release);

    // kills within 5 s of each other: a streak, each one a little higher (Settings -> Advanced)
    static ULONGLONG lastKill = 0;
    static int streak = 0;
    const ULONGLONG now = GetTickCount64();
    streak = lastKill && now - lastKill < 5000 ? streak + 1 : 1;
    lastKill = now;

    if (Config::menu.killSoundOn)
    {
        const float rise = Config::menu.killStreakPitch ? 1.0f + 0.08f * static_cast<float>(std::min(streak - 1, 6)) : 1.0f;
        Play(Config::menu.killSound, true, Config::menu.killPitch * rise);
    }

    if (Config::menu.killEffectOn)
    {
        const int effect = Config::menu.killEffectRandom ? static_cast<int>(((now * 2654435761ull) >> 16) % EFFECT_COUNT) :
            std::clamp(Config::menu.killEffect, 0, EFFECT_COUNT - 1);
        Vector_t at = body;
        at.z += std::clamp(Config::menu.killEffectHeight, 0.0f, 90.0f);
        World::SpawnEffect(EFFECTS[effect], at);
    }
}

void Effects::Preview(int sound, bool kill)
{
    Play(sound, kill, kill ? Config::menu.killPitch : Config::menu.hitPitch);
}

void Effects::PreloadAll()
{
    for (const char* particle : EFFECTS)
        World::Preload(particle);

    WarmUpSound();
}

void Effects::WarmUpSound()
{
    // a moment of silence: Windows' audio is up before the first hit
    static const std::vector<std::uint8_t> silence = MakeWav(0.05f, 0.0f, [](float) { return 0.0f; });
    PlaySoundA(reinterpret_cast<LPCSTR>(silence.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);

    // the picked hit / kill sounds made now (not on the first hit)
    std::lock_guard lock(g_mutex);
    const int volume = std::clamp(Config::menu.effectVolume, 0, 100);

    for (const auto [sound, pitch] : { std::pair{ Config::menu.hitSound, Config::menu.hitPitch }, std::pair{ Config::menu.killSound, Config::menu.killPitch } })
    {
        const int clamped = std::clamp(sound, 0, Effects::SOUND_COUNT - 1);

        if (clamped >= OWN_SOUNDS)
            continue;

        const int pitchPercent = static_cast<int>(std::lround(std::clamp(pitch, 0.25f, 4.0f) * 100.0f));
        auto [it, made] = g_made.try_emplace({ clamped, volume, pitchPercent });

        if (made)
            it->second = MakeOwnSound(clamped, static_cast<float>(volume) / 100.0f, static_cast<float>(pitchPercent) / 100.0f);
    }
}

void Effects::TestEffect(int effect)
{
    World::SpawnInFront(EFFECTS[std::clamp(effect, 0, EFFECT_COUNT - 1)]);
}
