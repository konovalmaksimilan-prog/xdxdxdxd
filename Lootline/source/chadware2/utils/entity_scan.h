#pragma once

#include <Windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include "../interfaces/interfaces.h"

// A fast walk over the game's entities: their table is read directly, like the game's own lookup does (GetBaseEntity
// @client+0x9F8400 on 14196: CGameEntitySystem +0x10 = 64 blocks of 512 identities, 0x70 bytes each; an identity: +0x00
// the entity, +0x10 its handle (index | serial << 15), +0x20 its designer name). Empty blocks are skipped whole, no call
// per slot.
//
// Why: the World / charm / skin scans called GetBaseEntity for every slot - 16k-32k calls every 150 ms (smoke colour),
// 500 ms (dropped guns), 1 s (glowing charms), 2 s (sky / fog) on the game thread: the user's micro freezes
// (2026-11-05). A walk visits only the live entities (a few hundred) and costs microseconds.
namespace EntityScan
{
    inline constexpr int NETWORKED_LAST = 0x3FFF;   // networked entities: 0 .. 0x3FFF
    inline constexpr int ALL_LAST = 0x7FFE;         // client-side ones (charms) 0x4000 and up

    // visit(context, index, entity, designer name or null) for every live entity in [first, last]; false stops the walk.
    // Game thread. Returns how many were visited.
    using Visit = bool (*)(void* context, int index, void* entity, const char* designer);

    namespace detail
    {
        constexpr int BLOCK = 512;
        constexpr int BLOCKS = 64;
        constexpr std::size_t IDENTITY = 0x70;

        inline int Walk(std::uint8_t* system, int first, int last, Visit visit, void* context)
        {
            int visited = 0;

            __try
            {
                for (int block = first / BLOCK; block <= last / BLOCK && block < BLOCKS; ++block)
                {
                    std::uint8_t* identities = *reinterpret_cast<std::uint8_t**>(system + 0x10 + static_cast<std::size_t>(block) * 8);

                    if (!identities)
                        continue;   // a whole empty block

                    const int from = (std::max)(first, block * BLOCK);
                    const int to = (std::min)(last, block * BLOCK + BLOCK - 1);

                    for (int index = from; index <= to; ++index)
                    {
                        std::uint8_t* identity = identities + static_cast<std::size_t>(index & (BLOCK - 1)) * IDENTITY;
                        void* entity = *reinterpret_cast<void**>(identity);

                        if (!entity || (*reinterpret_cast<const std::uint32_t*>(identity + 0x10) & 0x7FFF) != static_cast<std::uint32_t>(index))
                            continue;

                        ++visited;

                        if (!visit(context, index, entity, *reinterpret_cast<const char* const*>(identity + 0x20)))
                            return visited;
                    }
                }
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
            }

            return visited;
        }
    }

    inline int ForEach(int first, int last, Visit visit, void* context)
    {
        if (!visit || !I::GameEntity || !I::GameEntity->Instance)
            return 0;

        return detail::Walk(reinterpret_cast<std::uint8_t*>(I::GameEntity->Instance), (std::max)(0, first), (std::min)(last, ALL_LAST), visit,
            context);
    }

    // the designer name is exactly `expected` (null-safe)
    inline bool Named(const char* designer, const char* expected)
    {
        return designer && std::strcmp(designer, expected) == 0;
    }

    struct Found
    {
        int index = 0;
        void* entity = nullptr;
        const char* designer = nullptr;
    };

    using Filter = bool (*)(const char* designer);

    // the live entities in [first, last] whose designer name passes `filter` (null: all) into `out` (cleared first)
    inline void Collect(int first, int last, Filter filter, std::vector<Found>& out)
    {
        out.clear();

        struct Context
        {
            Filter filter;
            std::vector<Found>* out;
        } context{ filter, &out };

        ForEach(first, last, [](void* raw, int index, void* entity, const char* designer)
        {
            auto* context = static_cast<Context*>(raw);

            if (!context->filter || context->filter(designer))
                context->out->push_back({ index, entity, designer });

            return true;
        }, &context);
    }
}
