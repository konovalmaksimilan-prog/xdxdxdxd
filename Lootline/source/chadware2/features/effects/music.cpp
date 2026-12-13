#include "music.h"

#include <Windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cctype>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "../unboxer/unboxer.h"

#pragma comment(lib, "winmm.lib")

namespace
{
    struct Entry
    {
        std::uint16_t archive = 0;     // 0x7FFF: in the _dir file itself
        std::uint32_t offset = 0;
        std::uint32_t length = 0;
        std::vector<std::uint8_t> preload;
    };

    struct Request
    {
        enum Kind { None, Play, Stop, Volume, Quit } kind = None;
        std::string path;              // "sounds/music/<kit>/<file>.vsnd_c"
        int volume = 60;
    };

    std::mutex g_mutex;
    std::condition_variable g_wake;
    Request g_request;                 // the latest (a newer one replaces it)
    bool g_pending = false;
    std::thread g_thread;
    bool g_started = false;

    // worker thread only
    std::unordered_map<std::string, Entry> g_index;   // sounds/music/... only
    std::filesystem::path g_dirVpk;
    bool g_indexed = false;
    bool g_open = false;               // the MCI alias is open
    unsigned g_plays = 0;              // each song its own alias and temp file
    wchar_t g_alias[32] = L"lootline_music0";

    std::filesystem::path GameFolder()   // ...\game\csgo (client.dll is in csgo\bin\win64)
    {
        wchar_t path[MAX_PATH] = {};
        const HMODULE client = GetModuleHandleW(L"client.dll");

        if (!client || !GetModuleFileNameW(client, path, MAX_PATH))
            return {};

        return std::filesystem::path(path).parent_path().parent_path().parent_path();
    }

    std::string ReadString(const std::vector<std::uint8_t>& data, std::size_t& at)
    {
        const std::size_t start = at;
        while (at < data.size() && data[at] != 0)
            ++at;
        std::string text(reinterpret_cast<const char*>(data.data() + start), at - start);
        ++at;
        return text;
    }

    // The VPK's directory tree (extension / path / name), keeping the music files only.
    void Index()
    {
        g_indexed = true;
        g_dirVpk = GameFolder() / "pak01_dir.vpk";

        std::ifstream file(g_dirVpk, std::ios::binary);
        if (!file)
        {
            Unboxer::LogLine("music: pak01_dir.vpk not found - music kits can't play");
            return;
        }

        std::uint32_t header[3]{};
        file.read(reinterpret_cast<char*>(header), sizeof(header));
        if (header[0] != 0x55AA1234u || (header[1] != 1 && header[1] != 2))
            return;

        if (header[1] == 2)
            file.seekg(16, std::ios::cur);

        const std::size_t treeStart = static_cast<std::size_t>(file.tellg());
        std::vector<std::uint8_t> tree(header[2]);
        file.read(reinterpret_cast<char*>(tree.data()), static_cast<std::streamsize>(tree.size()));
        if (!file)
            return;

        std::size_t at = 0;
        while (at < tree.size())
        {
            const std::string extension = ReadString(tree, at);
            if (extension.empty())
                break;

            while (at < tree.size())
            {
                const std::string folder = ReadString(tree, at);
                if (folder.empty())
                    break;

                const bool music = extension == "vsnd_c" && folder.rfind("sounds/music/", 0) == 0;

                while (at < tree.size())
                {
                    const std::string name = ReadString(tree, at);
                    if (name.empty())
                        break;

                    if (at + 18 > tree.size())
                        return;

                    Entry entry;
                    std::uint16_t preload = 0;
                    std::memcpy(&preload, tree.data() + at + 4, 2);
                    std::memcpy(&entry.archive, tree.data() + at + 6, 2);
                    std::memcpy(&entry.offset, tree.data() + at + 8, 4);
                    std::memcpy(&entry.length, tree.data() + at + 12, 4);
                    at += 18;

                    if (music)
                        entry.preload.assign(tree.begin() + static_cast<std::ptrdiff_t>(at), tree.begin() + static_cast<std::ptrdiff_t>(at + preload));

                    at += preload;

                    if (music)
                    {
                        // archive 0x7FFF: its data follows the tree in the _dir file
                        if (entry.archive == 0x7FFF)
                            entry.offset += static_cast<std::uint32_t>(treeStart + tree.size());
                        g_index[folder + "/" + name + "." + extension] = std::move(entry);
                    }
                }
            }
        }

        char line[96];
        snprintf(line, sizeof(line), "music: %zu music kit files found", g_index.size());
        Unboxer::LogLine(line);
    }

    bool ReadFile(const Entry& entry, std::vector<std::uint8_t>& out)
    {
        std::filesystem::path archive = g_dirVpk;

        if (entry.archive != 0x7FFF)
        {
            char name[32];
            snprintf(name, sizeof(name), "pak01_%03u.vpk", static_cast<unsigned>(entry.archive));
            archive = g_dirVpk.parent_path() / name;
        }

        std::ifstream file(archive, std::ios::binary);
        if (!file)
            return false;

        out = entry.preload;
        const std::size_t at = out.size();
        out.resize(at + entry.length);
        file.seekg(entry.offset);
        file.read(reinterpret_cast<char*>(out.data() + at), entry.length);
        return static_cast<bool>(file);
    }

    void Mci(const wchar_t* command)
    {
        mciSendStringW(command, nullptr, 0, nullptr);
    }

    void Close()
    {
        if (g_open)
        {
            wchar_t command[64];
            swprintf(command, 64, L"stop %s", g_alias);
            Mci(command);
            swprintf(command, 64, L"close %s wait", g_alias);
            Mci(command);
            g_open = false;
        }
    }

    void SetVolumeNow(int volume)
    {
        if (!g_open)
            return;

        wchar_t command[96];
        swprintf(command, 96, L"setaudio %s volume to %d", g_alias, std::clamp(volume, 0, 100) * 10);
        Mci(command);
    }

    void PlayNow(const std::string& path, int volume)
    {
        Close();

        if (!g_indexed)
            Index();

        const auto found = g_index.find(path);
        std::vector<std::uint8_t> data;

        if (found == g_index.end() || !ReadFile(found->second, data) || data.size() < 8)
        {
            Unboxer::LogLine(("music: not found - " + path).c_str());
            return;
        }

        // the resource header's size is its first number; the MP3 frames follow it
        std::uint32_t headerSize = 0;
        std::memcpy(&headerSize, data.data(), 4);
        if (headerSize >= data.size())
            return;

        wchar_t temp[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, temp);

        // a temp file of its own (8 in turn: one an old song still holds is skipped)
        std::filesystem::path mp3;
        bool written = false;

        for (int attempt = 0; attempt < 8 && !written; ++attempt)
        {
            ++g_plays;
            wchar_t fileName[48];
            swprintf(fileName, 48, L"lootline_music_%u.mp3", g_plays % 8);
            mp3 = std::filesystem::path(temp) / fileName;

            std::ofstream out(mp3, std::ios::binary | std::ios::trunc);
            if (!out)
                continue;
            out.write(reinterpret_cast<const char*>(data.data() + headerSize), static_cast<std::streamsize>(data.size() - headerSize));
            written = static_cast<bool>(out);
        }

        if (!written)
        {
            Unboxer::LogLine("music: couldn't write the song's temp file");
            return;
        }

        swprintf(g_alias, 32, L"lootline_music%u", g_plays);
        const std::wstring open = L"open \"" + mp3.wstring() + L"\" type mpegvideo alias " + g_alias;

        if (const MCIERROR error = mciSendStringW(open.c_str(), nullptr, 0, nullptr); error != 0)
        {
            wchar_t text[256] = {};
            mciGetErrorStringW(error, text, 256);
            char line[400];
            snprintf(line, sizeof(line), "music: Windows couldn't open %s (%u: %ls)", path.c_str(), static_cast<unsigned>(error), text);
            Unboxer::LogLine(line);
            return;
        }

        g_open = true;
        SetVolumeNow(volume);
        wchar_t play[64];
        swprintf(play, 64, L"play %s", g_alias);
        Mci(play);
    }

    void Worker()
    {
        for (;;)
        {
            Request request;
            {
                std::unique_lock lock(g_mutex);
                g_wake.wait(lock, [] { return g_pending; });
                request = g_request;
                g_pending = false;
            }

            switch (request.kind)
            {
            case Request::Play: PlayNow(request.path, request.volume); break;
            case Request::Stop: Close(); break;
            case Request::Volume: SetVolumeNow(request.volume); break;
            case Request::Quit: Close(); return;
            default: break;
            }
        }
    }

    void Send(Request request)
    {
        std::lock_guard lock(g_mutex);

        if (!g_started)
        {
            if (request.kind == Request::Quit)
                return;
            g_thread = std::thread(Worker);
            g_started = true;
        }

        // a volume change doesn't replace a play that's still waiting
        if (request.kind == Request::Volume && g_pending && g_request.kind == Request::Play)
            g_request.volume = request.volume;
        else
            g_request = std::move(request);

        g_pending = true;
        g_wake.notify_one();
    }
}

void Music::Play(const std::string& kit, const std::string& file, int volume)
{
    // only names made of letters, digits and _ (they come from items_game and Lootline's own list)
    const auto plain = [](const std::string& text) {
        return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }); };

    if (!plain(kit) || !plain(file))
        return;

    Request request;
    request.kind = Request::Play;
    request.path = "sounds/music/" + kit + "/" + file + ".vsnd_c";
    request.volume = volume;
    Send(std::move(request));
}

void Music::Stop()
{
    Request request;
    request.kind = Request::Stop;
    Send(std::move(request));
}

void Music::SetVolume(int volume)
{
    Request request;
    request.kind = Request::Volume;
    request.volume = volume;
    Send(std::move(request));
}

void Music::Shutdown()
{
    Request request;
    request.kind = Request::Quit;
    Send(std::move(request));

    std::thread thread;
    {
        std::lock_guard lock(g_mutex);
        thread = std::move(g_thread);
    }

    if (thread.joinable())
        thread.join();
}
