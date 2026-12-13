#include "workshop_models.h"

#include <Windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "../unboxer/unboxer.h"

namespace
{
    // ── a .vpk (Valve's pack: a directory tree of files, their data in the same file or in <name>_000.vpk, _001...) ──
    struct Entry
    {
        std::uint16_t archive = 0;      // 0x7FFF = in the directory file itself
        std::uint32_t offset = 0;
        std::uint32_t length = 0;       // in the archive (after the preload bytes)
        std::uint64_t preloadAt = 0;    // where its preload bytes are in the directory file
        std::uint16_t preload = 0;
        [[nodiscard]] std::uint64_t Size() const { return static_cast<std::uint64_t>(preload) + length; }
    };

    struct Vpk
    {
        std::wstring dir;       // the directory file (<name>_dir.vpk, or a single <name>.vpk)
        std::wstring base;      // <name> for the archives (<name>_000.vpk)
        std::uint64_t dataStart = 0;   // in the directory file: where its own data starts (after the tree)
        std::string item;
        std::string title;
        std::unordered_map<std::string, Entry> files;   // lowercase "x/y.vmdl_c"
    };

    std::vector<std::unique_ptr<Vpk>> g_vpks;            // only the ones with models in them
    std::vector<WorkshopModels::Model> g_models;
    std::deque<std::pair<std::wstring, std::string>> g_toScan;   // .vpk path, item id
    std::unordered_map<std::string, std::string> g_titles;     // item id -> title
    bool g_scanned = false;
    int g_downloads = 0;

    std::unordered_map<std::string, ModelCheck::Result> g_checks;   // model path -> its check inside the .vpk

    std::string Narrow(const std::wstring& text)
    {
        if (text.empty())
            return {};

        const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
        std::string out(static_cast<std::size_t>(length), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length, nullptr, nullptr);
        return out;
    }

    std::wstring Widen(const std::string& text)
    {
        if (text.empty())
            return {};

        const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        std::wstring out(static_cast<std::size_t>(length), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length);
        return out;
    }

    std::string Lower(std::string text)
    {
        for (char& c : text)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    }

    bool ReadAt(const std::wstring& path, std::uint64_t offset, void* out, std::uint32_t size)
    {
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (file == INVALID_HANDLE_VALUE)
            return false;

        LARGE_INTEGER at{};
        at.QuadPart = static_cast<LONGLONG>(offset);
        DWORD got = 0;
        const bool ok = SetFilePointerEx(file, at, nullptr, FILE_BEGIN) && ReadFile(file, out, size, &got, nullptr) && got == size;
        CloseHandle(file);
        return ok;
    }

    // `size` bytes of `entry` from `offset` (its preload bytes first, then the archive's)
    bool ReadEntry(const Vpk& vpk, const Entry& entry, std::uint64_t offset, void* out, std::uint32_t size)
    {
        if (offset + size > entry.Size())
            return false;

        auto* bytes = static_cast<std::uint8_t*>(out);

        if (offset < entry.preload)
        {
            const std::uint32_t part = static_cast<std::uint32_t>(std::min<std::uint64_t>(size, entry.preload - offset));

            if (!ReadAt(vpk.dir, entry.preloadAt + offset, bytes, part))
                return false;

            bytes += part;
            size -= part;
            offset += part;
        }

        if (size == 0)
            return true;

        const std::uint64_t inArchive = offset - entry.preload;

        if (entry.archive == 0x7FFF)
            return ReadAt(vpk.dir, vpk.dataStart + entry.offset + inArchive, bytes, size);

        wchar_t suffix[16];
        swprintf_s(suffix, L"_%03u.vpk", static_cast<unsigned>(entry.archive));
        return ReadAt(vpk.base + suffix, entry.offset + inArchive, bytes, size);
    }

    // the whole tree of a .vpk (versions 1 and 2)
    bool ReadTree(const std::wstring& path, Vpk& vpk)
    {
        std::uint32_t header[3]{};

        if (!ReadAt(path, 0, header, sizeof(header)) || header[0] != 0x55AA1234u || (header[1] != 1 && header[1] != 2) || header[2] == 0 ||
            header[2] > 256u * 1024 * 1024)
            return false;

        const std::uint64_t treeStart = header[1] == 2 ? 28 : 12;
        std::vector<char> tree(header[2]);

        if (!ReadAt(path, treeStart, tree.data(), header[2]))
            return false;

        vpk.dir = path;
        vpk.dataStart = treeStart + header[2];
        vpk.base = path;

        if (vpk.base.size() > 8 && _wcsicmp(vpk.base.c_str() + vpk.base.size() - 8, L"_dir.vpk") == 0)
            vpk.base.resize(vpk.base.size() - 8);
        else if (vpk.base.size() > 4)
            vpk.base.resize(vpk.base.size() - 4);

        std::size_t at = 0;
        const std::size_t end = tree.size();
        const auto text = [&]() -> std::string
        {
            const std::size_t start = at;
            while (at < end && tree[at] != '\0')
                ++at;
            std::string out(tree.data() + start, at - start);
            ++at;   // the zero
            return out;
        };

        while (at < end)
        {
            const std::string extension = text();
            if (extension.empty())
                break;

            while (at < end)
            {
                const std::string folder = text();
                if (folder.empty())
                    break;

                while (at < end)
                {
                    const std::string name = text();
                    if (name.empty())
                        break;

                    if (at + 18 > end)
                        return false;

                    Entry entry;
                    std::memcpy(&entry.preload, tree.data() + at + 4, 2);
                    std::memcpy(&entry.archive, tree.data() + at + 6, 2);
                    std::memcpy(&entry.offset, tree.data() + at + 8, 4);
                    std::memcpy(&entry.length, tree.data() + at + 12, 4);
                    at += 18;
                    entry.preloadAt = treeStart + at;
                    at += entry.preload;

                    std::string full = folder == " " ? std::string() : folder + "/";
                    full += name;
                    full += '.';
                    full += extension;
                    vpk.files.emplace(Lower(std::move(full)), entry);
                }
            }
        }

        return true;
    }

    std::string TitleOf(const std::wstring& folder)
    {
        const std::wstring path = folder + L"\\publish_data.txt";
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (file == INVALID_HANDLE_VALUE)
            return {};

        char buffer[8192] = {};
        DWORD got = 0;
        ReadFile(file, buffer, sizeof(buffer) - 1, &got, nullptr);
        CloseHandle(file);

        // "title"		"..."
        const char* key = std::strstr(buffer, "\"title\"");
        if (!key)
            return {};

        const char* open = std::strchr(key + 7, '"');
        const char* close = open ? std::strchr(open + 1, '"') : nullptr;
        return open && close ? std::string(open + 1, close) : std::string();
    }

    // one .vpk of the queue: its models into the list (the .vpk kept only when it has some)
    void ScanOne()
    {
        const auto [path, item] = g_toScan.front();
        g_toScan.pop_front();

        auto vpk = std::make_unique<Vpk>();

        if (!ReadTree(path, *vpk))
            return;

        vpk->item = item;
        vpk->title = g_titles[item];
        const int index = static_cast<int>(g_vpks.size());
        int found = 0;

        for (const auto& [name, entry] : vpk->files)
        {
            const bool player = name.rfind("characters/models/", 0) == 0;
            const bool weapon = name.rfind("weapons/models/", 0) == 0;

            if ((!player && !weapon) || name.size() < 8 || name.compare(name.size() - 7, 7, ".vmdl_c") != 0)
                continue;

            WorkshopModels::Model model;
            model.path = name.substr(0, name.size() - 2);   // "....vmdl_c" -> "....vmdl"
            const std::size_t slash = model.path.find_last_of('/');
            model.name = model.path.substr(slash + 1, model.path.size() - slash - 1 - 5);
            const std::size_t parent = slash > 0 ? model.path.find_last_of('/', slash - 1) : std::string::npos;
            model.folder = parent != std::string::npos ? model.path.substr(parent + 1, slash - parent - 1) : std::string();
            model.item = item;
            model.title = vpk->title;
            model.target = weapon ? ModelCheck::Target::Weapon : ModelCheck::Target::Player;
            model.vpk = index;
            g_models.push_back(std::move(model));
            ++found;
        }

        if (found > 0)
        {
            char line[256];
            snprintf(line, sizeof(line), "workshop models: %d in item %s (%s)", found, item.c_str(), vpk->title.substr(0, 80).c_str());
            Unboxer::LogLine(line);
            g_vpks.push_back(std::move(vpk));
        }

        if (g_toScan.empty())
            std::sort(g_models.begin(), g_models.end(), [](const WorkshopModels::Model& a, const WorkshopModels::Model& b) { return a.path < b.path; });
    }

    // ── the copy job ──
    struct CopyJob
    {
        bool active = false;
        int vpk = -1;
        std::deque<std::string> queue;          // references ("x.vmat")
        std::unordered_set<std::string> seen;   // lowercase compiled names
        WorkshopModels::Progress progress;
        std::wstring csgo;
        std::vector<std::string> written;
    };

    CopyJob g_copy;

    bool WriteWhole(const std::wstring& path, const std::vector<std::uint8_t>& data)
    {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (file == INVALID_HANDLE_VALUE)
            return false;

        DWORD wrote = 0;
        const bool ok = ::WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &wrote, nullptr) && wrote == data.size();
        CloseHandle(file);
        return ok;
    }

    // %USERPROFILE%\.lootline\workshop_copied.txt: what was copied where (to find and delete it again)
    void NoteCopied(const std::vector<std::string>& files, const std::string& model, const std::string& item)
    {
        wchar_t profile[MAX_PATH] = {};
        if (!GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH))
            return;

        const std::wstring path = std::wstring(profile) + L"\\.lootline\\workshop_copied.txt";
        const HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (file == INVALID_HANDLE_VALUE)
            return;

        std::string text = "# " + model + " (Workshop item " + item + ")\r\n";
        for (const std::string& name : files)
            text += "csgo/" + name + "\r\n";

        DWORD wrote = 0;
        ::WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &wrote, nullptr);
        CloseHandle(file);
    }

    void FinishCopy(bool ok, const std::string& error)
    {
        g_copy.active = false;
        g_copy.progress.busy = false;
        g_copy.progress.done = true;
        g_copy.progress.ok = ok;
        g_copy.progress.error = error;

        if (!g_copy.written.empty() && g_copy.vpk >= 0)
            NoteCopied(g_copy.written, g_copy.progress.path, g_vpks[static_cast<std::size_t>(g_copy.vpk)]->item);

        char line[400];
        snprintf(line, sizeof(line), "workshop models: %s %s - %d files copied (%llu KB), %d the game had, %d missing%s%s",
            g_copy.progress.path.c_str(), ok ? "copied" : "NOT copied", g_copy.progress.files,
            static_cast<unsigned long long>(g_copy.progress.bytes / 1024), g_copy.progress.skipped, g_copy.progress.missing,
            error.empty() ? "" : " - ", error.c_str());
        Unboxer::LogLine(line);
    }

    void CopyStep()
    {
        const Vpk& vpk = *g_vpks[static_cast<std::size_t>(g_copy.vpk)];
        std::uint64_t budget = 24ull * 1024 * 1024;   // per frame
        int steps = 0;

        while (!g_copy.queue.empty() && budget > 0 && steps < 64)
        {
            ++steps;
            const std::string reference = g_copy.queue.front();
            g_copy.queue.pop_front();
            const std::string compiled = Lower(reference + "_c");

            if (!g_copy.seen.insert(compiled).second)
                continue;

            // CS2 has it (its own, or copied before): left as it is
            if (ModelCheck::GameHas(reference))
            {
                ++g_copy.progress.skipped;
                continue;
            }

            const auto it = vpk.files.find(compiled);

            if (it == vpk.files.end())
            {
                ++g_copy.progress.missing;
                continue;
            }

            const std::uint64_t size = it->second.Size();

            if (size > 1024ull * 1024 * 1024)
            {
                ++g_copy.progress.missing;
                continue;
            }

            std::vector<std::uint8_t> data(static_cast<std::size_t>(size));

            if (size > 0 && !ReadEntry(vpk, it->second, 0, data.data(), static_cast<std::uint32_t>(size)))
            {
                FinishCopy(false, "couldn't read " + compiled + " from the Workshop download");
                return;
            }

            std::wstring target = g_copy.csgo + L"\\";
            for (const wchar_t c : Widen(compiled))
                target += c == L'/' ? L'\\' : c;

            if (!WriteWhole(target, data))
            {
                FinishCopy(false, "couldn't write csgo/" + compiled + " (is the game folder read-only?)");
                return;
            }

            g_copy.written.push_back(compiled);
            ++g_copy.progress.files;
            g_copy.progress.bytes += size;
            budget = budget > size ? budget - size : 0;

            // what it needs in turn (a model: its materials, skeletons, arms...; a material: its textures)
            std::vector<std::string> references;
            const ModelCheck::ReadFn read = [&data](std::uint64_t offset, void* out, std::uint32_t bytes)
            {
                if (offset + bytes > data.size())
                    return false;
                std::memcpy(out, data.data() + offset, bytes);
                return true;
            };

            if (ModelCheck::References(data.size(), read, references))
                for (std::string& next : references)
                    g_copy.queue.push_back(std::move(next));
        }

        if (g_copy.queue.empty())
            FinishCopy(true, {});
    }
}

std::wstring WorkshopModels::Folder()
{
    // <steamapps>\common\Counter-Strike Global Offensive\game\csgo -> <steamapps>\workshop\content\730
    std::wstring folder = ModelCheck::CsgoFolder();

    for (int up = 0; up < 4 && !folder.empty(); ++up)
    {
        const std::size_t slash = folder.find_last_of(L"\\/");
        folder = slash == std::wstring::npos ? std::wstring() : folder.substr(0, slash);
    }

    if (folder.empty())
        return {};

    folder += L"\\workshop\\content\\730";
    const DWORD attributes = GetFileAttributesW(folder.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) ? folder : std::wstring();
}

void WorkshopModels::Rescan()
{
    if (g_copy.active)
        return;   // the copy reads one of them

    g_vpks.clear();
    g_models.clear();
    g_toScan.clear();
    g_titles.clear();
    g_checks.clear();
    g_scanned = true;
    g_downloads = 0;

    const std::wstring root = Folder();

    if (root.empty())
        return;

    WIN32_FIND_DATAW item{};
    const HANDLE items = FindFirstFileW((root + L"\\*").c_str(), &item);

    if (items == INVALID_HANDLE_VALUE)
        return;

    do
    {
        if (!(item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || item.cFileName[0] == L'.')
            continue;

        const std::wstring folder = root + L"\\" + item.cFileName;
        const std::string id = Narrow(item.cFileName);
        bool any = false;

        WIN32_FIND_DATAW file{};
        const HANDLE files = FindFirstFileW((folder + L"\\*.vpk").c_str(), &file);

        if (files == INVALID_HANDLE_VALUE)
            continue;

        do
        {
            const std::wstring name = file.cFileName;
            const bool directory = name.size() > 8 && _wcsicmp(name.c_str() + name.size() - 8, L"_dir.vpk") == 0;
            // an archive of a pack (<name>_000.vpk): read through its directory file
            const bool archive = name.size() > 8 && name[name.size() - 8] == L'_' && iswdigit(name[name.size() - 7]) &&
                iswdigit(name[name.size() - 6]) && iswdigit(name[name.size() - 5]);

            if (directory || !archive)
            {
                g_toScan.emplace_back(folder + L"\\" + name, id);
                any = true;
            }
        } while (FindNextFileW(files, &file));

        FindClose(files);

        if (any)
        {
            g_titles[id] = TitleOf(folder);
            ++g_downloads;
        }
    } while (FindNextFileW(items, &item));

    FindClose(items);
}

const std::vector<WorkshopModels::Model>& WorkshopModels::List()
{
    if (!g_scanned)
        Rescan();

    return g_models;
}

bool WorkshopModels::Scanning()
{
    return !g_toScan.empty();
}

int WorkshopModels::Downloads()
{
    return g_downloads;
}

bool WorkshopModels::InGameFolder(const std::string& path)
{
    std::wstring file = ModelCheck::CsgoFolder();

    if (file.empty())
        return false;

    file += L'\\';
    for (const wchar_t c : Widen(path))
        file += c == L'/' ? L'\\' : c;
    file += L"_c";
    return GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES;
}

ModelCheck::Result WorkshopModels::Check(const Model& model)
{
    if (const auto it = g_checks.find(model.path); it != g_checks.end())
        return it->second;

    ModelCheck::Result result;

    if (model.vpk >= 0 && model.vpk < static_cast<int>(g_vpks.size()))
    {
        const Vpk& vpk = *g_vpks[static_cast<std::size_t>(model.vpk)];
        const auto it = vpk.files.find(model.path + "_c");

        if (it != vpk.files.end())
        {
            const Entry& entry = it->second;
            const ModelCheck::ReadFn read = [&](std::uint64_t offset, void* out, std::uint32_t size) { return ReadEntry(vpk, entry, offset, out, size); };
            const ModelCheck::HasFn has = [&](const std::string& name) { return vpk.files.count(name) != 0; };
            result = ModelCheck::CheckData(entry.Size(), read, has, model.target);
        }
    }

    g_checks[model.path] = result;
    return result;
}

bool WorkshopModels::StartCopy(const Model& model)
{
    if (g_copy.active || model.vpk < 0 || model.vpk >= static_cast<int>(g_vpks.size()))
        return false;

    g_copy = CopyJob{};
    g_copy.csgo = ModelCheck::CsgoFolder();

    if (g_copy.csgo.empty())
        return false;

    g_copy.active = true;
    g_copy.vpk = model.vpk;
    g_copy.queue.push_back(model.path);
    g_copy.progress.busy = true;
    g_copy.progress.path = model.path;
    return true;
}

WorkshopModels::Progress WorkshopModels::GetProgress()
{
    return g_copy.progress;
}

const std::vector<std::string>& WorkshopModels::GameFolderModels(ModelCheck::Target target, bool rescan)
{
    static std::vector<std::string> lists[2];
    static bool read[2]{};
    const int which = target == ModelCheck::Target::Weapon ? 1 : 0;
    std::vector<std::string>& list = lists[which];

    if (read[which] && !rescan)
        return list;

    read[which] = true;
    list.clear();

    const std::filesystem::path csgo(ModelCheck::CsgoFolder());
    const std::filesystem::path folder = csgo / (which ? L"weapons" : L"characters") / L"models";
    std::error_code ec;

    if (csgo.empty() || !std::filesystem::is_directory(folder, ec))
        return list;

    for (auto it = std::filesystem::recursive_directory_iterator(folder, ec); !ec && it != std::filesystem::recursive_directory_iterator() &&
        list.size() < 1000; it.increment(ec))
    {
        if (!it->is_regular_file(ec) || it->path().extension() != ".vmdl_c")
            continue;

        const std::u8string relative8 = std::filesystem::relative(it->path(), csgo, ec).generic_u8string();
        std::string relative(reinterpret_cast<const char*>(relative8.c_str()), relative8.size());

        if (ec || relative.size() < 3)
            continue;

        relative.resize(relative.size() - 2);   // "....vmdl_c" -> "....vmdl"
        list.push_back(Lower(std::move(relative)));
    }

    std::sort(list.begin(), list.end());
    return list;
}

void WorkshopModels::Tick()
{
    if (g_copy.active)
        CopyStep();
    else if (!g_toScan.empty())
        ScanOne();
}
