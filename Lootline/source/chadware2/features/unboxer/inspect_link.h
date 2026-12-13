#pragma once

#include <string>

#include "unboxer.h"

// Add items -> From an inspect link: an item from a CS2 inspect link, without the internet.
//
// The links CS2 makes now (and the "gen" ones people share) carry the whole item in the link: after
// "csgo_econ_action_preview" comes hex - a key byte, the item's CEconItemPreviewDataBlock (protobuf) XOR'd with the key,
// then 4 checksum bytes. That's read here: the gun / knife / gloves, finish, float, pattern, StatTrak and its kills, the
// name tag, stickers (slot, wear, rotation, offsets) and the charm (pattern, offsets).
//
// The old links (S...A...D... / M...A...D...) only point at an item in someone's inventory: reading those needs Valve's
// servers, which Lootline doesn't talk to - they get a message.
namespace InspectLink
{
    struct Result
    {
        bool ok = false;
        std::string message;      // what went wrong (English: the menu translates)
        Unboxer::Item item;       // ok: ready for Unboxer::AddItem
    };

    [[nodiscard]] Result Parse(const std::string& link);
}
