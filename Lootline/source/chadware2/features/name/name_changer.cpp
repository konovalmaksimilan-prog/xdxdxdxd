#include "name_changer.h"

#include <Windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

#include "../unboxer/unboxer.h"
#include "../../config/config.h"

namespace
{
    constexpr std::uint32_t NAME_FLAGS = 0x8080;       // how engine2 registers "name"
    constexpr std::uint32_t USERINFO_BIT = 1u << 9;    // what "setinfo name" checks for
    constexpr std::size_t MAX_GLYPHS = 32;             // CS2 cuts names past 32

    std::uint32_t* g_flags = nullptr;   // the name convar's flags (render thread)
    std::uint32_t g_originalFlags = 0;
    bool g_searched = false;

    std::mutex g_mutex;
    std::string g_current;              // what was sent last (the menu shows it)

    bool Readable(const void* address, std::size_t size)
    {
        __try
        {
            volatile std::uint8_t probe = 0;
            for (std::size_t i = 0; i < size; i += 8)
                probe = static_cast<const volatile std::uint8_t*>(address)[i];
            (void)probe;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // engine2: the "\0name\0" string; each lea rdx, [it] followed within 64 bytes by lea rcx, [registration]; the
    // registration's data pointer (+8) -> its flags (+0x30). Only the one registered with exactly 0x8080 (the name
    // convar itself; the other "name" registrations are commands / other things).
    std::uint32_t* FindNameFlags()
    {
        const auto* base = reinterpret_cast<const std::uint8_t*>(GetModuleHandleA("engine2.dll"));

        if (!base)
            return nullptr;

        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
        const std::uint8_t* text = nullptr;
        std::size_t textSize = 0;
        const std::uint8_t* rdata = nullptr;
        std::size_t rdataSize = 0;

        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
        {
            if (std::memcmp(section->Name, ".text", 6) == 0)
                text = base + section->VirtualAddress, textSize = section->Misc.VirtualSize;
            else if (std::memcmp(section->Name, ".rdata", 7) == 0)
                rdata = base + section->VirtualAddress, rdataSize = section->Misc.VirtualSize;
        }

        if (!text || !rdata || textSize < 80)
            return nullptr;

        static constexpr char needle[] = "\0name\0";
        const std::uint8_t* name = nullptr;

        for (std::size_t i = 0; i + sizeof(needle) - 1 <= rdataSize; ++i)
        {
            if (std::memcmp(rdata + i, needle, sizeof(needle) - 1) == 0)
            {
                name = rdata + i + 1;
                break;
            }
        }

        if (!name)
            return nullptr;

        for (std::size_t i = 0; i + 80 < textSize; ++i)
        {
            const std::uint8_t* p = text + i;

            if (p[0] != 0x48 || p[1] != 0x8D || p[2] != 0x15)
                continue;

            std::int32_t displacement = 0;
            std::memcpy(&displacement, p + 3, sizeof(displacement));

            if (p + 7 + displacement != name)
                continue;

            for (std::size_t k = 7; k < 71; ++k)
            {
                const std::uint8_t* q = p + k;

                if (q[0] != 0x48 || q[1] != 0x8D || q[2] != 0x0D)
                    continue;

                std::memcpy(&displacement, q + 3, sizeof(displacement));
                const std::uint8_t* registration = q + 7 + displacement;

                if (!Readable(registration + 8, sizeof(void*)))
                    break;

                const auto* data = *reinterpret_cast<std::uint8_t* const*>(registration + 8);

                if (data && Readable(data + 0x30, sizeof(std::uint32_t)))
                {
                    auto* flags = reinterpret_cast<std::uint32_t*>(const_cast<std::uint8_t*>(data) + 0x30);

                    if ((*flags & ~USERINFO_BIT) == NAME_FLAGS)
                        return flags;
                }

                break;
            }
        }

        return nullptr;
    }

    bool Unlock()
    {
        if (!g_searched)
        {
            g_searched = true;
            g_flags = FindNameFlags();

            if (g_flags)
                g_originalFlags = *g_flags & ~USERINFO_BIT;

            Unboxer::LogLine(g_flags ? "name changer: the name convar found" : "name changer: the name convar NOT found (a CS2 update?)");
        }

        if (!g_flags)
            return false;

        *g_flags |= USERINFO_BIT;
        return true;
    }

    void Lock()
    {
        if (g_flags)
            *g_flags = g_originalFlags;
    }

    // UTF-8 -> one string per character (a Cyrillic letter is 2 bytes: cut between characters, never inside one)
    std::vector<std::string> Glyphs(const std::string& text)
    {
        std::vector<std::string> glyphs;

        for (std::size_t i = 0; i < text.size();)
        {
            const auto c = static_cast<unsigned char>(text[i]);
            const std::size_t length = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
            glyphs.push_back(text.substr(i, length));
            i += length;
        }

        return glyphs;
    }

    std::string Join(const std::vector<std::string>& glyphs, std::size_t from, std::size_t count)
    {
        std::string out;
        for (std::size_t i = 0; i < count; ++i)
            out += glyphs[(from + i) % glyphs.size()];
        return out;
    }

    bool Blank(const std::string& text)
    {
        return std::all_of(text.begin(), text.end(), [](char c) { return c == ' '; });
    }

    // The animation's frame number `step` of the name.
    std::string FrameAt(const std::string& name, int animation, unsigned step)
    {
        const std::vector<std::string> glyphs = Glyphs(name);

        if (glyphs.empty())
            return {};

        switch (animation)
        {
        case 1:   // scroll: a window sliding over the name and a gap, round and round
        {
            std::vector<std::string> loop = glyphs;
            loop.insert(loop.end(), 3, " ");
            return Join(loop, step % loop.size(), std::min(loop.size(), MAX_GLYPHS));
        }
        case 2:   // typewriter: one letter more each time, the whole name held for two
        {
            const std::size_t length = std::min(glyphs.size(), MAX_GLYPHS);
            const std::size_t at = step % (length + 2);
            return Join(glyphs, 0, std::min(at + 1, length));
        }
        case 3:   // cycle: "one|two|three" in turn
        {
            std::vector<std::string> parts;
            std::size_t start = 0;

            for (std::size_t bar = name.find('|'); ; bar = name.find('|', start))
            {
                std::string part = name.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
                if (!part.empty() && !Blank(part))
                    parts.push_back(part);
                if (bar == std::string::npos)
                    break;
                start = bar + 1;
            }

            if (parts.empty())
                return {};

            // Settings -> Advanced: in a random order (a fixed shuffle of the step, so a frame is the same each time)
            const std::size_t pick = Config::menu.nameRandomOrder ? ((step * 2654435761u) >> 7) % parts.size() : step % parts.size();
            return NameChanger::Clean(parts[pick]);
        }
        default:
            return Join(glyphs, 0, std::min(glyphs.size(), MAX_GLYPHS));
        }
    }

    void Send(const std::string& name)
    {
        Unboxer::RunConsoleCommand("setinfo name \"" + name + "\"");
        std::lock_guard lock(g_mutex);
        g_current = name;
    }
}

std::string NameChanger::Clean(const std::string& name)
{
    std::string out;

    for (const char c : name)
    {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 || c == '"' || c == ';' || c == '\\' || c == '\'' || u == 0x7F)
            continue;
        out += c;
    }

    const std::vector<std::string> glyphs = Glyphs(out);
    return glyphs.size() > MAX_GLYPHS ? Join(glyphs, 0, MAX_GLYPHS) : out;
}

std::string NameChanger::Current()
{
    std::lock_guard lock(g_mutex);
    return g_current;
}

bool NameChanger::Available()
{
    return !g_searched || g_flags != nullptr;
}

void NameChanger::Tick()
{
    static bool active = false;          // the name is ours right now
    static ULONGLONG lockAt = 0;         // turned off: the flags go back then (after the Steam name went through)
    static ULONGLONG nextAt = 0;
    static unsigned step = 0;
    static std::string sent;
    static std::string typed;            // the name / animation the last frames were made from
    static int typedAnimation = -1;
    static ULONGLONG typedAt = 0;

    const ULONGLONG now = GetTickCount64();
    // Cycle: the list's names, "one|two|three" (Clean keeps the bars)
    std::string name;

    if (Config::menu.nameAnimation == 3)
    {
        for (const std::string& entry : Config::menu.nameList)
        {
            const std::string clean = Clean(entry);
            if (!clean.empty() && !Blank(clean))
                name += (name.empty() ? "" : "|") + clean;
        }
    }
    else
    {
        name = Clean(Config::menu.customName);
    }

    const bool wanted = Config::menu.nameChanger && !name.empty() && !Blank(name);

    if (!wanted)
    {
        if (active)
        {
            // your Steam name back (panorama knows it), the convar's flags a little later. MyPersonaAPI.GetName() comes
            // wrapped in CS2's HTML (<span class="decorated-player-name...">) with &amp; and the like: the tags off, the
            // entities back to letters - the scoreboard showed the HTML itself (user report 2026-11-04).
            Unboxer::QueueMenuScript("(function () { var n = MyPersonaAPI.GetName().replace(/<[^>]*>/g, '')"
                ".replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '').replace(/&#0?39;/g, '').replace(/&amp;/g, '&')"
                ".replace(/[\"';\\\\]/g, '').substring(0, 32);"
                " GameInterfaceAPI.ConsoleCommand('setinfo name \"' + n + '\"'); })();");
            active = false;
            sent.clear();
            lockAt = now + 2000;
            std::lock_guard lock(g_mutex);
            g_current.clear();
        }

        if (lockAt && now >= lockAt)
        {
            lockAt = 0;
            Lock();
        }

        return;
    }

    lockAt = 0;

    // still typing: wait until it stopped for a moment, then start the animation over
    if (name != typed || Config::menu.nameAnimation != typedAnimation)
    {
        typed = name;
        typedAnimation = Config::menu.nameAnimation;
        typedAt = now;
        step = 0;
        return;
    }

    if (now - typedAt < 600 || now < nextAt || !Unlock())
        return;

    const bool animated = Config::menu.nameAnimation > 0;
    std::string frame = FrameAt(name, Config::menu.nameAnimation, step++);

    // a frame of only spaces (scroll's gap): the next one
    for (int tries = 0; animated && Blank(frame) && tries < 40; ++tries)
        frame = FrameAt(name, Config::menu.nameAnimation, step++);

    if (!frame.empty() && frame != sent)
    {
        Send(frame);
        sent = frame;
    }

    active = true;
    nextAt = now + (animated ? static_cast<ULONGLONG>(std::clamp(Config::menu.nameInterval, 0.1f, 10.0f) * 1000.0f) : 1000);
}
