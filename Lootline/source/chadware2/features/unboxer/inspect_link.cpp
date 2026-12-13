#include "inspect_link.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
    // ── a minimal protobuf reader (varint, fixed32, fixed64, length-delimited) ──
    struct Reader
    {
        const std::uint8_t* at;
        const std::uint8_t* end;

        bool Varint(std::uint64_t& out)
        {
            out = 0;

            for (int shift = 0; shift < 64 && at < end; shift += 7)
            {
                const std::uint8_t byte = *at++;
                out |= static_cast<std::uint64_t>(byte & 0x7F) << shift;

                if (!(byte & 0x80))
                    return true;
            }

            return false;
        }

        bool Fixed32(std::uint32_t& out)
        {
            if (end - at < 4)
                return false;

            std::memcpy(&out, at, 4);
            at += 4;
            return true;
        }

        bool Bytes(const std::uint8_t*& data, std::size_t& size)
        {
            std::uint64_t length = 0;

            if (!Varint(length) || length > static_cast<std::uint64_t>(end - at))
                return false;

            data = at;
            size = static_cast<std::size_t>(length);
            at += size;
            return true;
        }

        // a field we don't use
        bool Skip(int wire)
        {
            std::uint64_t value = 0;
            std::uint32_t fixed = 0;
            const std::uint8_t* data = nullptr;
            std::size_t size = 0;

            switch (wire)
            {
            case 0: return Varint(value);
            case 1: if (end - at < 8) return false; at += 8; return true;
            case 2: return Bytes(data, size);
            case 5: return Fixed32(fixed);
            default: return false;
            }
        }
    };

    float AsFloat(std::uint32_t bits)
    {
        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(value));
        return std::isfinite(value) ? value : 0.0f;
    }

    // CEconItemPreviewDataBlock.Sticker: 1 slot, 2 sticker_id, 3 wear, 4 scale, 5 rotation, 6 tint_id, 7 offset_x,
    // 8 offset_y, 9 offset_z, 10 pattern (floats are fixed32)
    struct Sticker
    {
        int slot = 0;
        int id = 0;
        float wear = 0.0f;
        float rotation = 0.0f;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        int pattern = 0;
    };

    bool ReadSticker(const std::uint8_t* data, std::size_t size, Sticker& out)
    {
        Reader r{ data, data + size };

        while (r.at < r.end)
        {
            std::uint64_t key = 0;

            if (!r.Varint(key))
                return false;

            const int field = static_cast<int>(key >> 3), wire = static_cast<int>(key & 7);

            if (wire == 0)
            {
                std::uint64_t value = 0;
                if (!r.Varint(value))
                    return false;

                if (field == 1) out.slot = static_cast<int>(value);
                else if (field == 2) out.id = static_cast<int>(value);
                else if (field == 10) out.pattern = static_cast<int>(value);
            }
            else if (wire == 5)
            {
                std::uint32_t bits = 0;
                if (!r.Fixed32(bits))
                    return false;

                const float value = AsFloat(bits);
                if (field == 3) out.wear = value;
                else if (field == 5) out.rotation = value;
                else if (field == 7) out.x = value;
                else if (field == 8) out.y = value;
                else if (field == 9) out.z = value;
            }
            else if (!r.Skip(wire))
            {
                return false;
            }
        }

        return true;
    }

    struct Block
    {
        int definition = 0, paintKit = 0, rarity = 0, quality = 0, seed = 0;
        std::uint32_t wearBits = 0;
        bool statTrak = false;
        int kills = 0;
        std::string name;
        std::vector<Sticker> stickers;
        std::vector<Sticker> charms;
    };

    // CEconItemPreviewDataBlock: 1 accountid, 2 itemid, 3 defindex, 4 paintindex, 5 rarity, 6 quality, 7 paintwear (float
    // bits as a varint), 8 paintseed, 9 killeaterscoretype, 10 killeatervalue, 11 customname, 12 stickers, ...,
    // 20 keychains
    bool ReadBlock(const std::uint8_t* data, std::size_t size, Block& out)
    {
        Reader r{ data, data + size };

        while (r.at < r.end)
        {
            std::uint64_t key = 0;

            if (!r.Varint(key))
                return false;

            const int field = static_cast<int>(key >> 3), wire = static_cast<int>(key & 7);

            if (wire == 0)
            {
                std::uint64_t value = 0;
                if (!r.Varint(value))
                    return false;

                switch (field)
                {
                case 3: out.definition = static_cast<int>(value); break;
                case 4: out.paintKit = static_cast<int>(value); break;
                case 5: out.rarity = static_cast<int>(value); break;
                case 6: out.quality = static_cast<int>(value); break;
                case 7: out.wearBits = static_cast<std::uint32_t>(value); break;
                case 8: out.seed = static_cast<int>(value); break;
                case 9: out.statTrak = true; break;
                case 10: out.kills = static_cast<int>(value); out.statTrak = true; break;
                default: break;
                }
            }
            else if (wire == 2)
            {
                const std::uint8_t* bytes = nullptr;
                std::size_t length = 0;
                if (!r.Bytes(bytes, length))
                    return false;

                if (field == 11)
                {
                    out.name.assign(reinterpret_cast<const char*>(bytes), length);
                }
                else if (field == 12 || field == 20)
                {
                    Sticker sticker;
                    if (!ReadSticker(bytes, length, sticker))
                        return false;
                    (field == 12 ? out.stickers : out.charms).push_back(sticker);
                }
            }
            else if (!r.Skip(wire))
            {
                return false;
            }
        }

        return out.definition > 0;
    }

    int HexDigit(char c)
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    // the part after "csgo_econ_action_preview" (or the whole text, a bare hex code)
    std::string Payload(const std::string& link)
    {
        std::string text = link;
        const std::size_t at = text.find("csgo_econ_action_preview");

        if (at != std::string::npos)
            text = text.substr(at + std::strlen("csgo_econ_action_preview"));

        // %20 / spaces / quotes around it
        for (std::size_t p; (p = text.find("%20")) != std::string::npos;)
            text.replace(p, 3, " ");

        const auto first = text.find_first_not_of(" \t\r\n\"'");
        if (first == std::string::npos)
            return {};

        text = text.substr(first);
        const auto last = text.find_first_of(" \t\r\n\"'");
        return last == std::string::npos ? text : text.substr(0, last);
    }
}

InspectLink::Result InspectLink::Parse(const std::string& link)
{
    Result result;
    const std::string payload = Payload(link);

    if (payload.empty())
    {
        result.message = "That doesn't look like an inspect link.";
        return result;
    }

    // the old kind: S<steam id>A<asset>D<number> / M<market id>A<asset>D<number>
    if ((payload[0] == 'S' || payload[0] == 'M') && payload.find('A') != std::string::npos && payload.find('D') != std::string::npos &&
        std::isdigit(static_cast<unsigned char>(payload.size() > 1 ? payload[1] : 'x')))
    {
        result.message = "That's an old-style link - it only points at an item in someone's inventory. Reading it needs Valve's servers, and Lootline doesn't go online. Links with the item in them (a long code of letters and numbers) work.";
        return result;
    }

    if (payload.size() < 12 || payload.size() % 2 != 0 ||
        !std::all_of(payload.begin(), payload.end(), [](char c) { return HexDigit(c) >= 0; }))
    {
        result.message = "That doesn't look like an inspect link.";
        return result;
    }

    std::vector<std::uint8_t> bytes(payload.size() / 2);

    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::uint8_t>(HexDigit(payload[i * 2]) * 16 + HexDigit(payload[i * 2 + 1]));

    // a masked link: everything XOR'd with its first byte
    if (const std::uint8_t key = bytes[0]; key != 0)
        for (std::uint8_t& b : bytes)
            b ^= key;

    // the key byte, the item, 4 checksum bytes (the checksum's left out of the read; without it as a fallback)
    Block block;
    const bool read = ReadBlock(bytes.data() + 1, bytes.size() - 5, block) ||
        (block = Block{}, ReadBlock(bytes.data() + 1, bytes.size() - 1, block));

    if (!read)
    {
        result.message = "Couldn't read the item in that link.";
        return result;
    }

    Unboxer::Item item;
    item.kind = Unboxer::Kind::Drop;
    item.definition = static_cast<std::uint16_t>(block.definition);
    item.paintKit = block.paintKit;
    item.seed = std::clamp(block.seed, 0, 1000);
    item.wear = std::clamp(AsFloat(block.wearBits), 0.0f, 1.0f);
    item.quality = block.quality > 0 ? block.quality : 4;
    item.statTrak = block.statTrak || item.quality == 9;
    item.kills = item.statTrak ? std::max(0, block.kills) : -1;
    item.rarity = Unboxer::SkinRarity(item.definition, item.paintKit, block.rarity > 0 ? block.rarity : 1);
    item.customName = block.name;

    for (const Sticker& sticker : block.stickers)
    {
        if (sticker.slot < 0 || sticker.slot >= Unboxer::STICKER_SLOTS || sticker.id <= 0)
            continue;

        Unboxer::Sticker& slot = item.stickers[static_cast<std::size_t>(sticker.slot)];
        slot.kit = sticker.id;
        slot.wear = std::clamp(sticker.wear, 0.0f, 1.0f);
        slot.rotation = sticker.rotation;
        slot.offsetX = sticker.x;
        slot.offsetY = sticker.y;
    }

    if (!block.charms.empty() && block.charms.front().id > 0)
    {
        const Sticker& charm = block.charms.front();
        item.charm = charm.id;
        item.charmSeed = charm.pattern;
        item.charmX = charm.x;
        item.charmY = charm.y;
        item.charmZ = charm.z;
    }

    if (!Unboxer::CanEdit(item))
    {
        result.message = "Only guns, knives and gloves can come from a link for now.";
        return result;
    }

    result.ok = true;
    result.item = item;
    return result;
}
