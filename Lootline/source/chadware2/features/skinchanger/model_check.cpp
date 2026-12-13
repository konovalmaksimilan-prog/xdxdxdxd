#include "model_check.h"

#include <Windows.h>

#include <cctype>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../../interfaces/interfaces.h"

namespace
{
    struct Cached
    {
        ModelCheck::Result result;
        std::uint64_t stamp = 0;   // the file's size and write time when checked
    };

    std::mutex g_mutex;
    std::unordered_map<std::string, Cached> g_cache;
    std::unordered_set<std::string> g_allowed;   // "Load it anyway", this session
    std::unordered_set<std::string> g_approved;  // "Model is OK" (lowercase)

    std::string LowerPath(std::string text)
    {
        for (char& c : text)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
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

    bool EndsWith(const std::string& text, const char* tail)
    {
        const std::size_t n = std::strlen(tail);
        return text.size() >= n && text.compare(text.size() - n, n, tail) == 0;
    }

    // "animation/skeletons/weapons/knife_karambit.vnmskel" -> "knife_karambit"
    std::string WeaponSkeleton(const std::string& reference)
    {
        static constexpr const char* prefix = "animation/skeletons/weapons/";
        const std::size_t at = reference.find(prefix);

        if (at == std::string::npos || !EndsWith(reference, ".vnmskel"))
            return {};

        const std::size_t start = at + std::strlen(prefix);
        return reference.substr(start, reference.size() - start - std::strlen(".vnmskel"));
    }

    // the verdict from what it needs (`references`) and which of those are there
    ModelCheck::Result Judge(const std::vector<std::string>& references, const ModelCheck::HasFn& alsoHas, ModelCheck::Target target)
    {
        using ModelCheck::Verdict;
        ModelCheck::Result result;
        bool body = false;
        std::string outdated, missing, part;
        int parts = 0;

        for (const std::string& reference : references)
        {
            // a body: CS2's character skeleton / graph for the third-person model (arms models have only the
            // first-person one, or none - they carry their own animation blocks)
            if (target == ModelCheck::Target::Player && (EndsWith(reference, ".vnmskel") || EndsWith(reference, ".vnmgraph")) &&
                reference.find("worldmodel") != std::string::npos)
                body = true;

            // a gun / knife: its weapon skeleton (the stock ones: animation/skeletons/weapons/<weapon>.vnmskel)
            if (target == ModelCheck::Target::Weapon && result.skeleton.empty())
                if (std::string skeleton = WeaponSkeleton(reference); !skeleton.empty())
                    result.skeleton = std::move(skeleton);

            if (ModelCheck::GameHas(reference))
                continue;

            if (alsoHas)
            {
                std::string compiled = reference + "_c";
                for (char& c : compiled)
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

                if (alsoHas(compiled))
                    continue;
            }

            ++result.missing;

            // the old animation system (AnimGraph 1: .vanmgrph graphs, the shared animsets): gone from CS2
            if (EndsWith(reference, ".vanmgrph") || reference.find("/animsets/") != std::string::npos)
            {
                if (outdated.empty())
                    outdated = reference;
            }
            // its first-person arms (a model of its own, often a separate download) or a material / texture: CS2 puts
            // its own default there
            else if (EndsWith(reference, ".vmat") || EndsWith(reference, ".vtex") ||
                (EndsWith(reference, ".vmdl") && (reference.find("_arm") != std::string::npos || reference.find("/arms/") != std::string::npos)))
            {
                ++parts;
                if (part.empty())
                    part = reference;
            }
            else if (missing.empty())
            {
                missing = reference;
            }
        }

        if (!outdated.empty())
        {
            result.verdict = Verdict::Outdated;
            result.detail = "needs " + outdated + " (CS2's old animation system)";
        }
        else if (target == ModelCheck::Target::Player && !body)
        {
            result.verdict = Verdict::NotPlayer;
            result.detail = "no character skeleton (first-person arms or a prop)";
        }
        else if (target == ModelCheck::Target::Weapon && result.skeleton.empty())
        {
            result.verdict = Verdict::NotWeapon;
            result.detail = "no weapon skeleton (animation/skeletons/weapons/...)";
        }
        else if (!missing.empty())
        {
            result.verdict = Verdict::Incomplete;
            result.detail = "needs " + missing + (result.missing > 1 ? " and " + std::to_string(result.missing - 1) + " more" : std::string());
        }
        else if (parts > 0)
        {
            result.verdict = Verdict::MissingParts;
            result.detail = "no " + part + (parts > 1 ? " and " + std::to_string(parts - 1) + " more" : std::string());
        }
        else
        {
            result.verdict = Verdict::Ok;
        }

        return result;
    }

    ModelCheck::Result Examine(std::uint64_t size, const ModelCheck::ReadFn& read, const ModelCheck::HasFn& alsoHas, ModelCheck::Target target)
    {
        std::vector<std::string> references;

        if (!ModelCheck::References(size, read, references))
        {
            ModelCheck::Result result;
            result.verdict = ModelCheck::Verdict::Damaged;
            result.detail = "the file is cut off or isn't a CS2 model";
            return result;
        }

        return Judge(references, alsoHas, target);
    }
}

bool ModelCheck::References(std::uint64_t fileSize, const ReadFn& read, std::vector<std::string>& out)
{
    out.clear();

    // the resource header: size, header version 12, version, block table offset, block count; 12 bytes per block
    struct Header { std::uint32_t size; std::uint16_t headerVersion; std::uint16_t version; std::uint32_t blockOffset; std::uint32_t blockCount; } header{};

    if (fileSize < 16 || !read(0, &header, sizeof(header)) || header.headerVersion != 12 || header.blockCount == 0 || header.blockCount > 4096)
        return false;

    std::vector<std::uint8_t> table(static_cast<std::size_t>(header.blockCount) * 12);

    if (!read(8ull + header.blockOffset, table.data(), static_cast<std::uint32_t>(table.size())))
        return false;

    std::uint64_t rerlStart = 0;
    std::uint32_t rerlSize = 0;

    for (std::uint32_t i = 0; i < header.blockCount; ++i)
    {
        char tag[5] = {};
        std::memcpy(tag, &table[i * 12], 4);
        std::uint32_t relative = 0, size = 0;
        std::memcpy(&relative, &table[i * 12 + 4], 4);
        std::memcpy(&size, &table[i * 12 + 8], 4);
        const std::uint64_t start = 8ull + header.blockOffset + i * 12ull + 4ull + relative;

        if (start + size > fileSize)
            return false;   // a block past the end: cut off

        if (std::strcmp(tag, "RERL") == 0)
        {
            rerlStart = start;
            rerlSize = size;
        }
    }

    // the files it needs (RERL: offset + count, 16 bytes each: an id, then the name's offset from where it's stored)
    if (rerlSize < 8 || rerlSize >= 4u * 1024 * 1024)
        return true;   // needs nothing

    std::vector<std::uint8_t> block(rerlSize);

    if (!read(rerlStart, block.data(), rerlSize))
        return false;

    std::uint32_t relative = 0, count = 0;
    std::memcpy(&relative, block.data(), 4);
    std::memcpy(&count, block.data() + 4, 4);

    for (std::uint32_t i = 0; i < count && i < 4096; ++i)
    {
        const std::uint64_t entry = static_cast<std::uint64_t>(relative) + i * 16ull;

        if (entry + 16 > block.size())
            break;

        std::int64_t nameOffset = 0;
        std::memcpy(&nameOffset, block.data() + entry + 8, 8);
        const std::int64_t name = static_cast<std::int64_t>(entry + 8) + nameOffset;

        if (name < 0 || name >= static_cast<std::int64_t>(block.size()))
            continue;

        const char* text = reinterpret_cast<const char*>(block.data() + name);
        const std::size_t length = strnlen(text, block.size() - static_cast<std::size_t>(name));

        if (length > 0)
            out.emplace_back(text, length);
    }

    return true;
}

std::wstring ModelCheck::CsgoFolder()
{
    // <game>\csgo: client.dll is in csgo\bin\win64
    wchar_t path[MAX_PATH] = {};
    const HMODULE client = GetModuleHandleW(L"client.dll");

    if (!client || !GetModuleFileNameW(client, path, MAX_PATH))
        return {};

    std::wstring folder(path);

    for (int up = 0; up < 3; ++up)
    {
        const std::size_t slash = folder.find_last_of(L"\\/");

        if (slash == std::wstring::npos)
            return {};

        folder.resize(slash);
    }

    return folder;
}

bool ModelCheck::GameHas(const std::string& reference)
{
    if (!I::FileSystem)
        return true;   // can't tell: don't call it missing

    const std::string compiled = reference + "_c";
    void* handle = I::FileSystem->Open(compiled.c_str());

    if (!handle)
        return false;

    I::FileSystem->Close(handle);
    return true;
}

ModelCheck::Result ModelCheck::Check(const std::string& model, Target target)
{
    if (model.empty())
        return {};

    std::wstring path = CsgoFolder();

    if (path.empty())
        return {};

    path += L'\\';
    for (const wchar_t c : Widen(model))
        path += c == L'/' ? L'\\' : c;
    path += L"_c";

    // the file as it is now: checked again when it changed
    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    std::uint64_t stamp = 0;

    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes))
        stamp = (static_cast<std::uint64_t>(attributes.ftLastWriteTime.dwHighDateTime) << 32 | attributes.ftLastWriteTime.dwLowDateTime) ^
            (static_cast<std::uint64_t>(attributes.nFileSizeLow) * 0x9E3779B97F4A7C15ull);

    const std::string key = model + (target == Target::Weapon ? "|w" : "|p");

    {
        std::lock_guard lock(g_mutex);
        const auto it = g_cache.find(key);

        if (it != g_cache.end() && it->second.stamp == stamp)
            return it->second.result;
    }

    Result result;
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE)
    {
        result.verdict = Verdict::Unreadable;
        result.detail = "the file can't be opened";
    }
    else
    {
        LARGE_INTEGER size{};
        GetFileSizeEx(file, &size);

        const ReadFn read = [file](std::uint64_t offset, void* out, std::uint32_t bytes)
        {
            LARGE_INTEGER at{};
            at.QuadPart = static_cast<LONGLONG>(offset);
            DWORD got = 0;
            return SetFilePointerEx(file, at, nullptr, FILE_BEGIN) && ReadFile(file, out, bytes, &got, nullptr) && got == bytes;
        };

        result = Examine(static_cast<std::uint64_t>(size.QuadPart), read, nullptr, target);
        CloseHandle(file);
    }

    std::lock_guard lock(g_mutex);
    g_cache[key] = { result, stamp };
    return result;
}

ModelCheck::Result ModelCheck::CheckData(std::uint64_t size, const ReadFn& read, const HasFn& alsoHas, Target target)
{
    return Examine(size, read, alsoHas, target);
}

void ModelCheck::Allow(const std::string& model)
{
    std::lock_guard lock(g_mutex);
    g_allowed.insert(model);
}

bool ModelCheck::Allowed(const std::string& model)
{
    std::lock_guard lock(g_mutex);
    return g_allowed.count(model) != 0;
}

void ModelCheck::SetApproved(const std::vector<std::string>& models)
{
    std::lock_guard lock(g_mutex);
    g_approved.clear();
    for (const std::string& model : models)
        g_approved.insert(LowerPath(model));
}

bool ModelCheck::Approved(const std::string& model)
{
    std::lock_guard lock(g_mutex);
    return !g_approved.empty() && g_approved.count(LowerPath(model)) != 0;
}

const char* ModelCheck::Tag(Verdict verdict)
{
    switch (verdict)
    {
    case Verdict::Ok: return "";
    case Verdict::MissingParts: return "parts missing";
    case Verdict::Outdated: return "outdated";
    case Verdict::Incomplete: return "incomplete";
    case Verdict::NotPlayer: return "arms / prop";
    case Verdict::NotWeapon: return "not a gun / knife";
    case Verdict::Damaged: return "damaged";
    default: return "unreadable";
    }
}

const char* ModelCheck::Title(Verdict verdict)
{
    switch (verdict)
    {
    case Verdict::Ok: return "";
    case Verdict::MissingParts: return "Some parts missing";
    case Verdict::Outdated: return "Outdated model";
    case Verdict::Incomplete: return "Incomplete model";
    case Verdict::NotPlayer: return "Not a player model";
    case Verdict::NotWeapon: return "Not a gun or knife model";
    case Verdict::Damaged: return "Corrupted model";
    default: return "Unreadable model";
    }
}

const char* ModelCheck::Explain(Verdict verdict)
{
    switch (verdict)
    {
    case Verdict::Ok: return "";
    case Verdict::MissingParts: return "Its first-person arms or some of its materials aren't there - it still loads, CS2 shows its own there.";
    case Verdict::Outdated: return "Outdated model - made for an older CS2 (the old animation system). Loading it can crash CS2.";
    case Verdict::Incomplete: return "Incomplete model - some of its files aren't there (download the whole pack). Loading it can crash CS2.";
    case Verdict::NotPlayer: return "Not a player model - this is first-person arms or a prop, not a body.";
    case Verdict::NotWeapon: return "Not a gun or knife model - it has no weapon skeleton, so CS2 can't animate it in your hands.";
    case Verdict::Damaged: return "Corrupted model - the file is cut off or isn't a CS2 model.";
    default: return "This model file can't be read.";
    }
}
