#include "neon.h"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <new>
#include <string>
#include <unordered_map>
#include <vector>

#include "../unboxer/unboxer.h"
#include "../skinchanger/model_check.h"
#include "../../interfaces/interfaces.h"
#include "../../utils/memory/patternscan/patternscan.h"
#include "../../../patterns.h"

namespace
{
    // scenesystem's mesh draw record (CS2 14196, CAnimatableSceneObjectDesc's draw array: add rbx, 0x70 per record)
    constexpr std::size_t RECORD_SIZE = 0x70;
    constexpr std::size_t RECORD_OBJECT = 0x18;     // the scene object the mesh belongs to
    constexpr std::size_t RECORD_MATERIAL = 0x20;   // CMaterial2* (the draw loop calls its vtable +0x28 for the layer's mode)
    constexpr std::size_t RECORD_COLOUR = 0x40;     // the draw's colour (Color: R, G, B, A) - the model's tint for this draw

    // The scene object's owner (the entity handle it draws for). Where it is moves with CS2 updates: +0xC0 on 14196,
    // gone from there on 14197 (2026-11-12: every neon look stopped finding its meshes). So it's found by itself: while
    // it isn't known, each drawn record's scene object is searched for the lit entities' handles (every 4 bytes up to
    // OWNER_SCAN_BYTES). An offset is kept only once it held the handles of OWNER_ENTITIES different entities (the
    // owner field holds each scene object's own entity; a field that points at one other entity - +0x200 of a charm's
    // scene object held the name tag's handle on 14197, which lit the charm instead of the name tag - can't pass).
    // Besides the lit entities, the ones always drawn in first person vote too (SetProbeHandles).
    constexpr int OWNER_SCAN_BYTES = 0x300;
    constexpr int OWNER_SLOTS = OWNER_SCAN_BYTES / 4;
    constexpr int OWNER_ENTITIES = 3;
    constexpr int OWNER_MIN_VOTES = 8;

    enum : int
    {
        GROUP_CHARMS = 0,
        GROUP_WEAPON = 1,
        GROUP_STATTRAK = 2,   // the StatTrak counter's body only: its digits (their own material) stay as they are
        GROUP_NAMETAG = 3,    // the name tag, all of it
        GROUPS = 4,
    };

    constexpr int MAX_PER_GROUP = 8;

    struct Group
    {
        std::atomic<std::uint32_t> handles[MAX_PER_GROUP]{};
        std::atomic<int> count{ 0 };
        std::atomic<void*> material{ nullptr };
        std::atomic<std::uint32_t> rgb{ 0 };   // GROUP_STATTRAK: its draws in this colour too (0xRRGGBB as bytes R, G, B)
    };

    // SEH only: a draw's material is the StatTrak counter's body (stattrak_module.vmat), not its digits
    // (stattrak_module_display[_knife].vmat). CMaterial2 vtable[0] = GetName.
    bool IsStatTrakBody(void* material)
    {
        __try
        {
            using NameFn = const char*(__fastcall*)(void*);
            const char* name = material ? reinterpret_cast<NameFn>((*static_cast<void***>(material))[0])(material) : nullptr;
            return name && std::strstr(name, "stattrak_module") && !std::strstr(name, "display");
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    Group g_groups[GROUPS];

    // World -> Hands (SetHands)
    struct Hands
    {
        std::atomic<std::uint32_t> handles[MAX_PER_GROUP]{};
        std::atomic<bool> glove[MAX_PER_GROUP]{};       // that part is a glove model
        std::atomic<int> count{ 0 };
        std::atomic<int> gloveLook{ 0 };
        std::atomic<int> sleeveLook{ 0 };
        std::atomic<void*> gloveNeon{ nullptr };        // neon in the part's colour (HandNeonMaterial)
        std::atomic<void*> sleeveNeon{ nullptr };
        std::atomic<void*> frost{ nullptr };            // Frost: the ice material (bare hands too)
    };

    Hands g_hands;

    // SEH only: the material's name (CMaterial2 vtable[0] = GetName), null if none
    const char* MaterialNameSafe(void* material)
    {
        __try
        {
            using NameFn = const char*(__fastcall*)(void*);
            return material ? reinterpret_cast<NameFn>((*static_cast<void***>(material))[0])(material) : nullptr;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }

    // Inventory -> StatTrak & name tag: these entities' draws in a colour (SetTints)
    struct TintGroup
    {
        std::atomic<std::uint32_t> handles[MAX_PER_GROUP]{};
        std::atomic<int> count{ 0 };
        std::atomic<std::uint32_t> rgb{ 0 };
    };

    TintGroup g_tints[2];
    // the owner handle's offset in a scene object (bytes), -1 = not found yet. +0xC0: read in game on 14197 (2026-11-14,
    // tools/scene_entity_probe.py) for the StatTrak counter, the name tag, charms, the first-person addons, arms and gun
    // - the same as on 14196. (+0x200 holds the entity a scene object is attached to: not this.)
    std::atomic<int> g_owner{ 0xC0 };
    std::atomic<int> g_ownerVotes[OWNER_SLOTS]{};   // while it isn't: how often each offset held one of the handles
    std::atomic<std::uint32_t> g_ownerEntities[OWNER_SLOTS]{};   // ... and which ones (a bit per handle, hashed)
    std::atomic<std::uint32_t> g_probe[8]{};        // SetProbeHandles
    std::atomic<bool> g_anyMatch{ false };          // a lit mesh was found (logged once)
    std::atomic<int> g_voteCalls{ 0 };              // draw calls that voted so far
    constexpr int OWNER_GIVE_UP = 20000;
    std::atomic<int> g_probeCount{ 0 };

    int Bits(std::uint32_t mask)
    {
        int n = 0;
        for (; mask; mask &= mask - 1)
            ++n;
        return n;
    }
    std::atomic<bool> g_hook{ false };
    std::atomic<bool> g_stopped{ false };

    // game thread only
    bool g_loggedOwner = false;
    bool g_loggedMiss = false;
    ULONGLONG g_litSince = 0;

    // ── the materials (KV3 text, the vmat format) ──
    // csgo_complex like CS2's own lit signs and bulbs (models/generic/sign_kit_01/..._glow_high: brightness 1.75; lamp
    // bulbs 4 / 4.5), a white body (default_mask) that takes the model's tint - the entity's render colour. Opaque, like
    // those (a translucent one has no mode in the opaque layers and wouldn't draw there).
#define LOOTLINE_KV3_HEADER "<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d} format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->\n"
#define LOOTLINE_TEXTURES \
    "\tg_tColor = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\n" \
    "\tg_tSelfIllumMask = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\n" \
    "\tg_tNormal = resource:\"materials/default/default_normal_tga_7be61377.vtex\"\n" \
    "\tg_tAmbientOcclusion = resource:\"materials/default/default_ao_tga_559f1ac6.vtex\"\n"

    // neon: glows in the tint (charms, and the Neon weapon material)
    constexpr const char* NEON_VMAT = LOOTLINE_KV3_HEADER
        "{\n"
        "\tshader = \"csgo_complex.vfx\"\n"
        "\tF_SELF_ILLUM = 1\n"
        "\tF_PAINT_VERTEX_COLORS = 1\n"
        "\tg_vColorTint = [ 1.000000, 1.000000, 1.000000, 1.000000 ]\n"
        "\tg_flModelTintAmount = 1.000000\n"
        "\tg_flMetalness = 0.000000\n"
        "\tg_flSelfIllumAlbedoFactor = 1.000000\n"
        "\tg_flSelfIllumBrightness = 1.500000\n"
        "\tg_flSelfIllumScale = 2.000000\n"
        "\tg_vSelfIllumTint = [ 1.000000, 1.000000, 1.000000, 0.000000 ]\n"
        LOOTLINE_TEXTURES
        "}\n";

    // gold / chrome: full metal in the colour, with a little light of its own (a metal with nothing to reflect goes dark)
    constexpr const char* GOLD_VMAT = LOOTLINE_KV3_HEADER
        "{\n"
        "\tshader = \"csgo_complex.vfx\"\n"
        "\tF_SELF_ILLUM = 1\n"
        "\tg_vColorTint = [ 1.000000, 0.766000, 0.336000, 1.000000 ]\n"
        "\tg_flModelTintAmount = 1.000000\n"
        "\tg_flMetalness = 1.000000\n"
        "\tg_flSelfIllumAlbedoFactor = 1.000000\n"
        "\tg_flSelfIllumBrightness = 0.000000\n"
        "\tg_flSelfIllumScale = 0.250000\n"
        "\tg_vSelfIllumTint = [ 1.000000, 1.000000, 1.000000, 0.000000 ]\n"
        LOOTLINE_TEXTURES
        "}\n";

    constexpr const char* CHROME_VMAT = LOOTLINE_KV3_HEADER
        "{\n"
        "\tshader = \"csgo_complex.vfx\"\n"
        "\tF_SELF_ILLUM = 1\n"
        "\tg_vColorTint = [ 0.920000, 0.940000, 0.980000, 1.000000 ]\n"
        "\tg_flModelTintAmount = 1.000000\n"
        "\tg_flMetalness = 1.000000\n"
        "\tg_flSelfIllumAlbedoFactor = 1.000000\n"
        "\tg_flSelfIllumBrightness = 0.000000\n"
        "\tg_flSelfIllumScale = 0.200000\n"
        "\tg_vSelfIllumTint = [ 1.000000, 1.000000, 1.000000, 0.000000 ]\n"
        LOOTLINE_TEXTURES
        "}\n";

    // a plain colour: the tint, lit like any model
    constexpr const char* SOLID_VMAT = LOOTLINE_KV3_HEADER
        "{\n"
        "\tshader = \"csgo_complex.vfx\"\n"
        "\tF_PAINT_VERTEX_COLORS = 1\n"
        "\tg_vColorTint = [ 1.000000, 1.000000, 1.000000, 1.000000 ]\n"
        "\tg_flModelTintAmount = 1.000000\n"
        "\tg_flMetalness = 0.000000\n"
        LOOTLINE_TEXTURES
        "}\n";

    // frost: ice over the gun / hands - CS2's frost crystals (materials/dev/frost.vtex, a normal map from the Cobblestone
    // update) as the surface, icy blue-white, a little light of its own so it stays bright in the shade
    constexpr const char* FROST_VMAT = LOOTLINE_KV3_HEADER
        "{\n"
        "\tshader = \"csgo_complex.vfx\"\n"
        "\tF_SELF_ILLUM = 1\n"
        "\tg_vColorTint = [ 0.780000, 0.900000, 1.000000, 1.000000 ]\n"
        "\tg_flModelTintAmount = 0.000000\n"
        "\tg_flMetalness = 0.000000\n"
        "\tg_flSelfIllumAlbedoFactor = 1.000000\n"
        "\tg_flSelfIllumBrightness = 0.000000\n"
        "\tg_flSelfIllumScale = 0.180000\n"
        "\tg_vSelfIllumTint = [ 0.700000, 0.880000, 1.000000, 0.000000 ]\n"
        "\tg_tColor = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\n"
        "\tg_tSelfIllumMask = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\n"
        "\tg_tNormal = resource:\"materials/dev/frost.vtex\"\n"
        "\tg_tAmbientOcclusion = resource:\"materials/default/default_ao_tga_559f1ac6.vtex\"\n"
        "}\n";

    struct MaterialSpec
    {
        const char* name;
        const char* text;
    };

    // by style (STYLE_NEON is the charms' material too)
    constexpr MaterialSpec SPECS[Neon::STYLE_COUNT] = {
        { nullptr, nullptr },
        { "materials/lootline/neon_charm.vmat", NEON_VMAT },
        { "materials/lootline/weapon_gold.vmat", GOLD_VMAT },
        { "materials/lootline/weapon_chrome.vmat", CHROME_VMAT },
        { "materials/lootline/weapon_solid.vmat", SOLID_VMAT },
        { "materials/lootline/weapon_frost.vmat", FROST_VMAT },
    };

    void* g_materials[Neon::STYLE_COUNT]{};
    bool g_materialTried[Neon::STYLE_COUNT]{};

    // tier0's KV3 text loader (exported): LoadKV3(KeyValues3*, CUtlString* error, const char* text, const KV3ID_t& format,
    // const char* (""), unsigned flags (0)) - the same arguments client.dll passes it.
    using LoadKV3Fn = bool(__fastcall*)(void* kv, void* error, const char* text, const void* format, const char* unknown, unsigned flags);
    // client.dll's KV3 context (CS2 keeps it on the stack, ~0x1220 bytes, flags at +0x1130): init(context, 0), then its root
    using Kv3InitFn = void*(__fastcall*)(void* context, int unknown);
    using Kv3RootFn = void*(__fastcall*)(void* context);
    // materialsystem2's CreateMaterial (CMaterialSystem2 vtable index 29; doesn't use `this`): (out handle, name, KV3, 0, 1)
    using CreateMaterialFn = void**(__fastcall*)(void* self, void** out, const char* name, void* kv, unsigned unknown, unsigned char flag);

    struct Kv3Id
    {
        const char* name;
        std::uint64_t first;
        std::uint64_t second;
    };

    // format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} - the ID the game's own LoadKV3 calls pass
    constexpr Kv3Id GENERIC_FORMAT{ "generic", 0x469806E97412167Cull, 0xE73790B53EE6F2AFull };

    constexpr std::size_t CONTEXT_SIZE = 0x2000;

    bool InModule(const void* address, const char* module)
    {
        const HMODULE base = GetModuleHandleA(module);
        MEMORY_BASIC_INFORMATION info{};

        if (!base || !address || !VirtualQuery(address, &info, sizeof(info)))
            return false;

        return info.AllocationBase == base;
    }

    // SEH only: the whole creation. Returns the material (CMaterial2*), or null + `step` = where it stopped.
    void* CreateSafe(LoadKV3Fn load, Kv3InitFn init, Kv3RootFn root, CreateMaterialFn create, void* context, const char* name,
        const char* text, const char*& step, const char*& error)
    {
        __try
        {
            step = "the KV3 context";
            init(context, 0);
            void* kv = root(context);

            if (!kv)
                return nullptr;

            step = "LoadKV3";
            void* message[2]{};   // CUtlString

            if (!load(kv, message, text, &GENERIC_FORMAT, "", 0))
            {
                error = static_cast<const char*>(message[0]);
                return nullptr;
            }

            step = "CreateMaterial";
            void* handle = nullptr;
            create(nullptr, &handle, name, kv, 0, 1);

            if (!handle)
                return nullptr;

            step = "the material handle";
            return *static_cast<void**>(handle);   // the resource binding's data: the CMaterial2
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }

    bool VtableInModule(void* object, const char* module)
    {
        __try
        {
            return InModule(*static_cast<void**>(object), module);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // a material from KV3 text (`text` must stay: kept for good by the caller), logged; null: not made. Game thread.
    void* MakeMaterial(const char* name, const char* text)
    {
        const MaterialSpec spec{ name, text };
        const HMODULE tier0 = GetModuleHandleA("tier0.dll");
        const auto load = tier0 ? reinterpret_cast<LoadKV3Fn>(GetProcAddress(tier0,
            "?LoadKV3@@YA_NPEAVKeyValues3@@PEAVCUtlString@@PEBDAEBUKV3ID_t@@2I@Z")) : nullptr;
        const auto init = M::ResolveCached([] { return reinterpret_cast<Kv3InitFn>(M::scan("client.dll", Patterns::Kv3ContextInit)); });
        const auto root = M::ResolveCached([] { return reinterpret_cast<Kv3RootFn>(M::scan("client.dll", Patterns::Kv3ContextRoot)); });
        const auto create = M::ResolveCached([] { return reinterpret_cast<CreateMaterialFn>(M::scan("materialsystem2.dll", Patterns::MaterialCreate)); });

        char line[256];

        if (!load || !init || !root || !create)
        {
            snprintf(line, sizeof(line), "materials: %s NOT made - missing%s%s%s%s", spec.name, load ? "" : " LoadKV3", init ? "" : " Kv3ContextInit",
                root ? "" : " Kv3ContextRoot", create ? "" : " MaterialCreate");
            Unboxer::LogLine(line);
            return nullptr;
        }

        // the context stays: the material may keep pointers into its data (a few KB, once per material)
        void* context = ::operator new(CONTEXT_SIZE, std::nothrow);

        if (!context)
            return nullptr;

        std::memset(context, 0, CONTEXT_SIZE);
        const char* step = "";
        const char* error = nullptr;
        void* material = CreateSafe(load, init, root, create, context, spec.name, spec.text, step, error);

        if (material && !VtableInModule(material, "materialsystem2.dll"))
            material = nullptr, step = "the material's check (not a CMaterial2)";

        if (material)
            snprintf(line, sizeof(line), "materials: %s ok", spec.name);
        else
            snprintf(line, sizeof(line), "materials: %s NOT made - failed at %s%s%.120s", spec.name, step, error ? ": " : "", error ? error : "");

        Unboxer::LogLine(line);
        return material;
    }

    // the style's material, made the first time (game thread); null: not made (logged once)
    void* MaterialFor(int style)
    {
        if (style <= Neon::STYLE_NONE || style >= Neon::STYLE_COUNT)
            return nullptr;

        if (g_materialTried[style])
            return g_materials[style];

        g_materialTried[style] = true;
        g_materials[style] = MakeMaterial(SPECS[style].name, SPECS[style].text);
        return g_materials[style];
    }

    // ── a knife's blade in neon: its own textures, the glow masked by its colour texture ──
    struct KnifeTextures
    {
        bool tried = false;
        std::string color, ao, normal;   // compiled names ("materials/.../x_color_psd_1234.vtex"), "" = none found
    };

    std::unordered_map<std::string, KnifeTextures> g_knifeTextures;   // knife model -> its textures
    std::unordered_map<std::string, void*> g_bladeMaterials;          // model + colour -> material (null: failed)
    std::deque<std::string> g_bladeTexts;                             // their KV3 text, kept (the material may point into it)

    // a file through CS2's file system (its packs or loose), whole
    bool ReadGameFile(const std::string& name, std::vector<std::uint8_t>& out)
    {
        if (!I::FileSystem)
            return false;

        void* handle = I::FileSystem->Open(name.c_str());

        if (!handle)
            return false;

        const std::uint64_t size = I::FileSystem->Size(handle);
        bool ok = size > 0 && size < 256ull * 1024 * 1024;

        if (ok)
        {
            out.resize(static_cast<std::size_t>(size));
            ok = I::FileSystem->Read(out.data(), static_cast<int>(size), handle) == static_cast<int>(size);
        }

        I::FileSystem->Close(handle);
        return ok;
    }

    std::vector<std::string> ReferencesOf(const std::string& compiled)
    {
        std::vector<std::uint8_t> data;
        std::vector<std::string> references;

        if (!ReadGameFile(compiled, data))
            return references;

        const ModelCheck::ReadFn read = [&data](std::uint64_t offset, void* out, std::uint32_t bytes)
        {
            if (offset + bytes > data.size())
                return false;
            std::memcpy(out, data.data() + offset, bytes);
            return true;
        };

        ModelCheck::References(data.size(), read, references);
        return references;
    }

    // the knife model's material's textures (a knife has one material: blade and handle)
    const KnifeTextures& TexturesOf(const std::string& model)
    {
        KnifeTextures& textures = g_knifeTextures[model];

        if (textures.tried)
            return textures;

        textures.tried = true;

        for (const std::string& reference : ReferencesOf(model + "_c"))
        {
            if (reference.size() < 5 || reference.compare(reference.size() - 5, 5, ".vmat") != 0)
                continue;

            for (const std::string& texture : ReferencesOf(reference + "_c"))
            {
                if (texture.find("_color") != std::string::npos && textures.color.empty())
                    textures.color = texture;
                else if (texture.find("_ao") != std::string::npos && textures.ao.empty())
                    textures.ao = texture;
                else if (texture.find("_normal") != std::string::npos && textures.normal.empty())
                    textures.normal = texture;
            }

            if (!textures.color.empty())
                break;
        }

        char line[400];
        snprintf(line, sizeof(line), "blade neon: %.160s -> %s", model.c_str(), textures.color.empty() ? "NO colour texture found" : textures.color.c_str());
        Unboxer::LogLine(line);
        return textures;
    }

    // the material for that knife in that colour (colours 16 steps a channel: the rainbow / a kill flash makes a few dozen)
    void* BladeMaterial(const std::string& model, std::uint32_t rgb)
    {
        rgb &= 0xF0F0F0u;
        char key[24];
        snprintf(key, sizeof(key), "|%06X", rgb);
        const std::string id = model + key;

        if (const auto it = g_bladeMaterials.find(id); it != g_bladeMaterials.end())
            return it->second;

        if (g_bladeMaterials.size() >= 256)
            return nullptr;   // enough: the whole knife instead

        const KnifeTextures& textures = TexturesOf(model);
        void* material = nullptr;

        if (!textures.color.empty())
        {
            // glow tint = the colour; the knife's own colour texture, its brightness the glow's mask; the render colour
            // (the gun's tint) left out - the handle keeps its own look
            const float r = static_cast<float>(rgb & 0xFF) / 255.0f, g = static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                        b = static_cast<float>((rgb >> 16) & 0xFF) / 255.0f;
            char text[2048];
            snprintf(text, sizeof(text), LOOTLINE_KV3_HEADER
                "{\n"
                "\tshader = \"csgo_complex.vfx\"\n"
                "\tF_SELF_ILLUM = 1\n"
                "\tg_vColorTint = [ 1.000000, 1.000000, 1.000000, 1.000000 ]\n"
                "\tg_flModelTintAmount = 0.000000\n"
                "\tg_flMetalness = 0.300000\n"
                "\tg_flSelfIllumAlbedoFactor = 0.000000\n"
                "\tg_flSelfIllumBrightness = 3.000000\n"
                "\tg_flSelfIllumScale = 2.500000\n"
                "\tg_vSelfIllumTint = [ %.4f, %.4f, %.4f, 0.000000 ]\n"
                "\tg_tColor = resource:\"%s\"\n"
                "\tg_tSelfIllumMask = resource:\"%s\"\n"
                "\tg_tNormal = resource:\"%s\"\n"
                "\tg_tAmbientOcclusion = resource:\"%s\"\n"
                "}\n",
                r, g, b, textures.color.c_str(), textures.color.c_str(),
                textures.normal.empty() ? "materials/default/default_normal_tga_7be61377.vtex" : textures.normal.c_str(),
                textures.ao.empty() ? "materials/default/default_ao_tga_559f1ac6.vtex" : textures.ao.c_str());

            g_bladeTexts.emplace_back(text);
            char name[96];
            snprintf(name, sizeof(name), "materials/lootline/blade_%zu_%06X.vmat", g_bladeMaterials.size(), rgb);
            material = MakeMaterial(name, g_bladeTexts.back().c_str());
        }

        g_bladeMaterials[id] = material;
        return material;
    }

    // ── World -> Hands ──
    std::unordered_map<std::uint32_t, void*> g_handNeon;   // colour -> neon material (null: failed)
    std::deque<std::string> g_handTexts;                    // their KV3 text, kept

    // neon in this colour (16 steps a channel, like the blade): the colour in the material, the model's tint left out -
    // so the model needn't be tinted, and the bare hand in a glove model keeps its own colour
    void* HandNeonMaterial(std::uint32_t rgb)
    {
        rgb &= 0xF0F0F0u;

        if (const auto it = g_handNeon.find(rgb); it != g_handNeon.end())
            return it->second;

        if (g_handNeon.size() >= 256)
            return nullptr;

        const float r = static_cast<float>(rgb & 0xFF) / 255.0f, g = static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                    b = static_cast<float>((rgb >> 16) & 0xFF) / 255.0f;
        char text[1536];
        snprintf(text, sizeof(text), LOOTLINE_KV3_HEADER
            "{\n"
            "\tshader = \"csgo_complex.vfx\"\n"
            "\tF_SELF_ILLUM = 1\n"
            "\tF_PAINT_VERTEX_COLORS = 1\n"
            "\tg_vColorTint = [ %.4f, %.4f, %.4f, 1.000000 ]\n"
            "\tg_flModelTintAmount = 0.000000\n"
            "\tg_flMetalness = 0.000000\n"
            "\tg_flSelfIllumAlbedoFactor = 1.000000\n"
            "\tg_flSelfIllumBrightness = 1.500000\n"
            "\tg_flSelfIllumScale = 2.000000\n"
            "\tg_vSelfIllumTint = [ 1.000000, 1.000000, 1.000000, 0.000000 ]\n"
            LOOTLINE_TEXTURES
            "}\n", r, g, b);

        g_handTexts.emplace_back(text);
        char name[80];
        snprintf(name, sizeof(name), "materials/lootline/hand_neon_%06X.vmat", rgb);
        void* material = MakeMaterial(name, g_handTexts.back().c_str());
        g_handNeon[rgb] = material;
        return material;
    }

    // A coloured glove's bare hand: CS2 tints a whole model in one colour (m_clrRender) and every glove model has the hand's
    // skin in it (bare_arm_*.vmat), so the skin's draws get a copy of its material that ignores the tint - its own colour
    // texture, normal and AO on csgo_complex. The draw hook notes each skin material it meets in a free slot (SkinCopyFor),
    // the game thread makes its copy (MakeSkinCopies).
    constexpr int SKIN_SLOTS = 16;
    std::atomic<void*> g_skinOriginal[SKIN_SLOTS]{};
    std::atomic<void*> g_skinCopy[SKIN_SLOTS]{};
    bool g_skinTried[SKIN_SLOTS]{};   // game thread

    // the draw hook (SEH-free): the copy for this skin material, null = none (yet: noted for the game thread)
    void* SkinCopyFor(void* original)
    {
        for (int i = 0; i < SKIN_SLOTS; ++i)
        {
            void* seen = g_skinOriginal[i].load(std::memory_order_acquire);

            if (!seen)
            {
                if (g_skinOriginal[i].compare_exchange_strong(seen, original, std::memory_order_acq_rel))
                    return nullptr;
            }

            if (seen == original)
                return g_skinCopy[i].load(std::memory_order_acquire);
        }

        return nullptr;
    }

    // game thread: the copies of the skin materials the draw hook noted
    void MakeSkinCopies()
    {
        for (int i = 0; i < SKIN_SLOTS; ++i)
        {
            void* original = g_skinOriginal[i].load(std::memory_order_acquire);

            if (!original || g_skinTried[i])
                continue;

            g_skinTried[i] = true;
            const char* name = MaterialNameSafe(original);
            std::string file = name ? name : "";
            std::string color, ao, normal;

            if (!file.empty())
            {
                if (file.size() < 5 || file.compare(file.size() - 5, 5, ".vmat") != 0)
                    file += ".vmat";

                for (const std::string& texture : ReferencesOf(file + "_c"))
                {
                    if (texture.find("_color") != std::string::npos && color.empty())
                        color = texture;
                    else if ((texture.find("ambientocclusion") != std::string::npos || texture.find("_ao") != std::string::npos) && ao.empty())
                        ao = texture;
                    else if (texture.find("_normal") != std::string::npos && normal.empty())
                        normal = texture;
                }
            }

            void* copy = nullptr;

            if (!color.empty())
            {
                char text[2048];
                snprintf(text, sizeof(text), LOOTLINE_KV3_HEADER
                    "{\n"
                    "\tshader = \"csgo_complex.vfx\"\n"
                    "\tg_vColorTint = [ 1.000000, 1.000000, 1.000000, 1.000000 ]\n"
                    "\tg_flModelTintAmount = 0.000000\n"
                    "\tg_flMetalness = 0.000000\n"
                    "\tg_tColor = resource:\"%s\"\n"
                    "\tg_tNormal = resource:\"%s\"\n"
                    "\tg_tAmbientOcclusion = resource:\"%s\"\n"
                    "}\n",
                    color.c_str(), normal.empty() ? "materials/default/default_normal_tga_7be61377.vtex" : normal.c_str(),
                    ao.empty() ? "materials/default/default_ao_tga_559f1ac6.vtex" : ao.c_str());

                g_handTexts.emplace_back(text);
                char copyName[64];
                snprintf(copyName, sizeof(copyName), "materials/lootline/hand_skin_%d.vmat", i);
                copy = MakeMaterial(copyName, g_handTexts.back().c_str());
            }

            char line[400];
            snprintf(line, sizeof(line), "hands: the skin %.160s -> %s", file.empty() ? "(no name)" : file.c_str(),
                copy ? "its own copy (keeps its colour on coloured gloves)" : color.empty() ? "NO colour texture found" : "the copy wasn't made");
            Unboxer::LogLine(line);
            g_skinCopy[i].store(copy, std::memory_order_release);
        }
    }

    // ── the draw records' layout, checked before anything is written into them ──
    // Swap writes materials into CS2's draw records at fixed places (RECORD_*). A CS2 update that moves them would make
    // that a write into the wrong field - a crash. So the first records drawn are looked at: their scene object must be a
    // scenesystem object and their material a materialsystem2 one (both: a vtable in that module), the second record too
    // (the stride). Most of them not: the layout moved - Neon stays off (logged), the game is left alone.
    constexpr int LAYOUT_SAMPLE = 48;                 // records looked at
    std::atomic<int> g_layout{ 0 };                   // 0 not known yet, 1 fine, -1 moved (Neon off)
    std::atomic<int> g_layoutSeen{ 0 };
    std::atomic<int> g_layoutGood{ 0 };
    std::atomic<bool> g_layoutLogged{ false };
    HMODULE g_sceneModule = nullptr;
    HMODULE g_materialModule = nullptr;

    bool VtableIn(const void* object, HMODULE module)
    {
        __try
        {
            MEMORY_BASIC_INFORMATION info{};
            const void* vtable = object ? *static_cast<void* const*>(object) : nullptr;
            return vtable && module && VirtualQuery(vtable, &info, sizeof(info)) && info.AllocationBase == module;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // a few records of this draw (the hook's thread); true = the layout is known to be fine
    bool LayoutFine(const std::uint8_t* records, int count)
    {
        const int state = g_layout.load(std::memory_order_acquire);

        if (state != 0)
            return state > 0;

        if (!g_sceneModule)
            g_sceneModule = GetModuleHandleA("scenesystem.dll");
        if (!g_materialModule)
            g_materialModule = GetModuleHandleA("materialsystem2.dll");

        for (int i = 0; i < count && i < 4; ++i)
        {
            const std::uint8_t* record = records + static_cast<std::size_t>(i) * RECORD_SIZE;
            const bool good = VtableIn(*reinterpret_cast<void* const*>(record + RECORD_OBJECT), g_sceneModule) &&
                VtableIn(*reinterpret_cast<void* const*>(record + RECORD_MATERIAL), g_materialModule);

            if (good)
                g_layoutGood.fetch_add(1, std::memory_order_relaxed);

            if (g_layoutSeen.fetch_add(1, std::memory_order_relaxed) + 1 >= LAYOUT_SAMPLE)
            {
                const int fine = g_layoutGood.load(std::memory_order_relaxed) * 10 >= LAYOUT_SAMPLE * 8 ? 1 : -1;
                int expected = 0;
                g_layout.compare_exchange_strong(expected, fine, std::memory_order_acq_rel);
                return g_layout.load(std::memory_order_acquire) > 0;
            }
        }

        return false;   // not sure yet: nothing written
    }

    // SEH only: which of `handles` the record's scene object belongs to (-1 = none). The owner's offset known: one
    // read. Not yet: the scene object searched, the offsets holding one of the handles get a vote (a few frames).
    int MatchOwner(const std::uint8_t* record, const std::uint32_t* handles, int count)
    {
        __try
        {
            const auto* object = *reinterpret_cast<const std::uint8_t* const*>(record + RECORD_OBJECT);

            if (!object || count <= 0)
                return -1;

            if (const int offset = g_owner.load(std::memory_order_relaxed); offset >= 0)
            {
                const std::uint32_t owner = *reinterpret_cast<const std::uint32_t*>(object + offset);

                if (owner == 0 || owner == 0xFFFFFFFFu)
                    return -1;

                for (int i = 0; i < count; ++i)
                    if (owner == handles[i])
                    {
                        g_anyMatch.store(true, std::memory_order_relaxed);
                        return i;
                    }

                return -1;
            }

            return -1;   // not known yet: Vote() finds it
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return -1;
        }
    }

    // SEH only, while the owner offset isn't known: every offset of the record's scene object that holds one of
    // `handles` gets a vote and that handle's bit; one that has held OWNER_ENTITIES different handles is kept.
    void Vote(const std::uint8_t* record, const std::uint32_t* handles, int count)
    {
        __try
        {
            const auto* object = *reinterpret_cast<const std::uint8_t* const*>(record + RECORD_OBJECT);

            if (!object || count <= 0)
                return;

            for (int slot = 2; slot < OWNER_SLOTS; ++slot)
            {
                const std::uint32_t value = *reinterpret_cast<const std::uint32_t*>(object + slot * 4);

                if (value == 0 || value == 0xFFFFFFFFu)
                    continue;

                for (int i = 0; i < count; ++i)
                {
                    if (value != handles[i])
                        continue;

                    const std::uint32_t bit = 1u << ((value * 2654435761u) >> 27);
                    const std::uint32_t entities = g_ownerEntities[slot].fetch_or(bit, std::memory_order_relaxed) | bit;
                    const int votes = g_ownerVotes[slot].fetch_add(1, std::memory_order_relaxed) + 1;
                    int expected = -1;

                    if (Bits(entities) >= OWNER_ENTITIES && votes >= OWNER_MIN_VOTES)
                        g_owner.compare_exchange_strong(expected, slot * 4, std::memory_order_relaxed);
                    break;
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    void SetGroup(int group, const std::uint32_t* handles, int count, void* material)
    {
        count = handles && material ? (count < 0 ? 0 : count > MAX_PER_GROUP ? MAX_PER_GROUP : count) : 0;

        for (int i = 0; i < count; ++i)
            g_groups[group].handles[i].store(handles[i], std::memory_order_relaxed);

        g_groups[group].material.store(material, std::memory_order_relaxed);
        g_groups[group].count.store(count, std::memory_order_release);
    }

    // something lit ~600 frames (a few seconds) and no scene object of it found (the owner offset moved again?): one
    // line, with the votes. Game thread.
    int g_litFrames = 0;
    bool g_loggedNoOwner = false;

    void NoteLit(bool lit)
    {
        if (!lit || g_loggedNoOwner || g_anyMatch.load(std::memory_order_relaxed) || ++g_litFrames < 600)
            return;

        g_loggedNoOwner = true;
        char line[256];
        int written = snprintf(line, sizeof(line), "neon: lit for 5 s but none of its meshes found (no scene object holds its handle) - votes:");

        for (int slot = 0; slot < OWNER_SLOTS && written < static_cast<int>(sizeof(line)) - 24; ++slot)
            if (const int votes = g_ownerVotes[slot].load(std::memory_order_relaxed); votes > 0)
                written += snprintf(line + written, sizeof(line) - written, " +0x%X=%d/%d", slot * 4, votes,
                    Bits(g_ownerEntities[slot].load(std::memory_order_relaxed)));

        Unboxer::LogLine(line);
    }

    void LogOwner()
    {
        const int owner = g_owner.load(std::memory_order_relaxed);

        if (owner >= 0 && !g_loggedOwner && g_anyMatch.load(std::memory_order_relaxed))
        {
            g_loggedOwner = true;
            char line[128];
            snprintf(line, sizeof(line), "neon: the lit meshes found (scene object owner at +0x%X%s)", static_cast<unsigned>(owner),
                Bits(g_ownerEntities[owner / 4].load(std::memory_order_relaxed)) > 0 ? ", found by the search" : "");
            Unboxer::LogLine(line);
        }
    }
}

void Neon::SetCharms(const std::uint32_t* handles, int count, int style)
{
    void* material = count > 0 && style > STYLE_NONE && g_hook.load(std::memory_order_acquire) ? MaterialFor(style) : nullptr;
    SetGroup(GROUP_CHARMS, handles, count, material);
    LogOwner();

    if (count <= 0 || !material)
    {
        g_litSince = 0;
        return;
    }

    const ULONGLONG now = GetTickCount64();

    if (!g_litSince)
        g_litSince = now;

    if (g_owner.load(std::memory_order_relaxed) < 0 && !g_loggedMiss && now - g_litSince > 4000)
    {
        g_loggedMiss = true;
        Unboxer::LogLine("neon charms: no mesh of the lit charm drawn in 4 s (scene object owner not found) - only the tint shows");
    }
}

void Neon::SetWeapon(const std::uint32_t* handles, int count, int style)
{
    void* material = count > 0 && style > STYLE_NONE && g_hook.load(std::memory_order_acquire) ? MaterialFor(style) : nullptr;
    SetGroup(GROUP_WEAPON, handles, count, material);
    LogOwner();
    NoteLit(material != nullptr);
}

bool Neon::SetKnifeBlade(const std::uint32_t* handles, int count, const char* knifeModel, std::uint32_t rgb)
{
    void* material = count > 0 && knifeModel && *knifeModel && g_hook.load(std::memory_order_acquire) ? BladeMaterial(knifeModel, rgb) : nullptr;

    if (count > 0 && !material)
        return false;

    SetGroup(GROUP_WEAPON, handles, count, material);
    LogOwner();
    return true;
}

void Neon::SetHands(const std::uint32_t* handles, const bool* gloves, int count, int gloveLook, std::uint32_t gloveRgb, int sleeveLook,
    std::uint32_t sleeveRgb)
{
    count = handles && gloves && (gloveLook > 0 || sleeveLook > 0) ? std::clamp(count, 0, MAX_PER_GROUP) : 0;
    const bool hook = count > 0 && g_hook.load(std::memory_order_acquire);

    if (hook && (gloveLook == 1 || sleeveLook == 1))
        MakeSkinCopies();

    for (int i = 0; i < count; ++i)
    {
        g_hands.handles[i].store(handles[i], std::memory_order_relaxed);
        g_hands.glove[i].store(gloves[i], std::memory_order_relaxed);
    }

    g_hands.gloveLook.store(gloveLook, std::memory_order_relaxed);
    g_hands.sleeveLook.store(sleeveLook, std::memory_order_relaxed);
    g_hands.gloveNeon.store(hook && gloveLook == 2 ? HandNeonMaterial(gloveRgb & 0xFFFFFFu) : nullptr, std::memory_order_relaxed);
    g_hands.sleeveNeon.store(hook && sleeveLook == 2 ? HandNeonMaterial(sleeveRgb & 0xFFFFFFu) : nullptr, std::memory_order_relaxed);
    g_hands.frost.store(hook && (gloveLook == HAND_LOOK_FROST || sleeveLook == HAND_LOOK_FROST) ? MaterialFor(STYLE_FROST) : nullptr,
        std::memory_order_relaxed);
    g_hands.count.store(count, std::memory_order_release);
    NoteLit(count > 0);
}

bool Neon::SetStatTrakGlow(const std::uint32_t* handles, int count, std::uint32_t rgb)
{
    void* material = count > 0 && g_hook.load(std::memory_order_acquire) ? MaterialFor(STYLE_NEON) : nullptr;
    g_groups[GROUP_STATTRAK].rgb.store(rgb & 0xFFFFFFu, std::memory_order_relaxed);
    SetGroup(GROUP_STATTRAK, handles, count, material);
    LogOwner();
    NoteLit(material != nullptr);
    return count <= 0 || material != nullptr;
}

bool Neon::SetNameTagGlow(const std::uint32_t* handles, int count, std::uint32_t rgb)
{
    void* material = count > 0 && g_hook.load(std::memory_order_acquire) ? MaterialFor(STYLE_NEON) : nullptr;
    g_groups[GROUP_NAMETAG].rgb.store(rgb & 0xFFFFFFu, std::memory_order_relaxed);
    SetGroup(GROUP_NAMETAG, handles, count, material);
    LogOwner();
    NoteLit(material != nullptr);
    return count <= 0 || material != nullptr;
}

void Neon::SetTints(int group, const std::uint32_t* handles, int count, std::uint32_t rgb)
{
    if (group < 0 || group > 1)
        return;

    TintGroup& tints = g_tints[group];
    count = handles ? std::clamp(count, 0, MAX_PER_GROUP) : 0;

    for (int i = 0; i < count; ++i)
        tints.handles[i].store(handles[i], std::memory_order_relaxed);

    tints.rgb.store(rgb & 0xFFFFFFu, std::memory_order_relaxed);
    tints.count.store(count, std::memory_order_release);
}

void Neon::SetProbeHandles(const std::uint32_t* handles, int count)
{
    count = handles ? std::clamp(count, 0, 8) : 0;

    for (int i = 0; i < count; ++i)
        g_probe[i].store(handles[i], std::memory_order_relaxed);

    g_probeCount.store(count, std::memory_order_release);
    LogOwner();
}

bool Neon::OwnerKnown()
{
    return g_owner.load(std::memory_order_relaxed) >= 0;
}

void Neon::SetHookActive(bool on)
{
    g_hook.store(on, std::memory_order_release);
    g_stopped.store(false, std::memory_order_release);
    Unboxer::LogLine(on ? "neon charms: draw hook ok" : "neon charms: draw hook NOT installed (signature) - charms only get the tint");
}

void Neon::Stop()
{
    g_stopped.store(true, std::memory_order_release);

    for (Group& group : g_groups)
        group.count.store(0, std::memory_order_release);

    g_hands.count.store(0, std::memory_order_release);
}

bool Neon::Ready()
{
    return g_hook.load(std::memory_order_acquire) && g_materials[STYLE_NEON] != nullptr;
}

bool Neon::HookActive()
{
    return g_hook.load(std::memory_order_acquire);
}

Neon::Swap::Swap(void* records, int count) noexcept
{
    if (!records || count <= 0 || g_stopped.load(std::memory_order_relaxed))
        return;

    if (!LayoutFine(static_cast<const std::uint8_t*>(records), count))
        return;

    // every lit handle with its group's material, flat
    std::uint32_t handles[GROUPS * MAX_PER_GROUP];
    void* materials[GROUPS * MAX_PER_GROUP];
    int groupOf[GROUPS * MAX_PER_GROUP];
    int total = 0;

    for (int g = 0; g < GROUPS; ++g)
    {
        Group& group = g_groups[g];
        const int n = group.count.load(std::memory_order_acquire);
        void* material = n > 0 ? group.material.load(std::memory_order_relaxed) : nullptr;

        if (!material)
            continue;

        for (int i = 0; i < n; ++i)
        {
            handles[total] = group.handles[i].load(std::memory_order_relaxed);
            materials[total] = material;
            groupOf[total] = g;
            ++total;
        }
    }

    // the tinted ones (their colour, flat)
    std::uint32_t tintHandles[2 * MAX_PER_GROUP];
    std::uint32_t tintColours[2 * MAX_PER_GROUP];
    int tints = 0;

    for (TintGroup& group : g_tints)
    {
        const int n = group.count.load(std::memory_order_acquire);
        const std::uint32_t rgb = group.rgb.load(std::memory_order_relaxed);

        for (int i = 0; i < n; ++i)
        {
            tintHandles[tints] = group.handles[i].load(std::memory_order_relaxed);
            tintColours[tints] = rgb;
            ++tints;
        }
    }

    // the hands (World -> Hands)
    std::uint32_t handHandles[MAX_PER_GROUP];
    bool handGlove[MAX_PER_GROUP];
    const int hands = g_hands.count.load(std::memory_order_acquire);

    for (int i = 0; i < hands; ++i)
    {
        handHandles[i] = g_hands.handles[i].load(std::memory_order_relaxed);
        handGlove[i] = g_hands.glove[i].load(std::memory_order_relaxed);
    }

    const int gloveLook = g_hands.gloveLook.load(std::memory_order_relaxed);
    const int sleeveLook = g_hands.sleeveLook.load(std::memory_order_relaxed);
    void* const gloveNeon = g_hands.gloveNeon.load(std::memory_order_relaxed);
    void* const sleeveNeon = g_hands.sleeveNeon.load(std::memory_order_relaxed);
    void* const handFrost = g_hands.frost.load(std::memory_order_relaxed);

    // the owner offset not known yet: every record votes, with the lit handles and the always-drawn ones (for a while:
    // never found after OWNER_GIVE_UP draw calls = the search stops, it costs time - logged by NoteLit with the votes)
    if (g_owner.load(std::memory_order_relaxed) < 0 && g_voteCalls.load(std::memory_order_relaxed) < OWNER_GIVE_UP)
    {
        std::uint32_t voters[GROUPS * MAX_PER_GROUP + 3 * MAX_PER_GROUP];
        int voterCount = 0;
        const auto add = [&](std::uint32_t handle)
        {
            if (handle == 0 || handle == 0xFFFFFFFFu || voterCount >= static_cast<int>(std::size(voters)))
                return;
            for (int k = 0; k < voterCount; ++k)
                if (voters[k] == handle)
                    return;
            voters[voterCount++] = handle;
        };

        const int probes = g_probeCount.load(std::memory_order_acquire);
        for (int k = 0; k < probes; ++k)
            add(g_probe[k].load(std::memory_order_relaxed));
        for (int k = 0; k < total; ++k)
            add(handles[k]);
        for (int k = 0; k < tints; ++k)
            add(tintHandles[k]);
        for (int k = 0; k < hands; ++k)
            add(handHandles[k]);

        // only draws with something to vote with count towards giving up (the main menu has nothing)
        if (voterCount > 0)
        {
            g_voteCalls.fetch_add(1, std::memory_order_relaxed);
            auto* all = static_cast<const std::uint8_t*>(records);
            for (int k = 0; k < count; ++k)
                Vote(all + static_cast<std::size_t>(k) * RECORD_SIZE, voters, voterCount);
        }
    }

    if (total == 0 && tints == 0 && hands == 0)
        return;

    auto* base = static_cast<std::uint8_t*>(records);

    for (int i = 0; i < count; ++i)
    {
        std::uint8_t* record = base + static_cast<std::size_t>(i) * RECORD_SIZE;

        if (total > 0 && saved_ < MAX)
        {
            int which = MatchOwner(record, handles, total);

            // the StatTrak counter: only its body glows, the digits keep their own material
            if (which >= 0 && groupOf[which] == GROUP_STATTRAK && !IsStatTrakBody(*reinterpret_cast<void**>(record + RECORD_MATERIAL)))
                which = -1;

            if (which >= 0)
            {
                void** slot = reinterpret_cast<void**>(record + RECORD_MATERIAL);
                index_[saved_] = i;
                material_[saved_] = *slot;
                *slot = materials[which];
                ++saved_;

                // ... in its colour (the neon takes the draw's colour)
                if ((groupOf[which] == GROUP_STATTRAK || groupOf[which] == GROUP_NAMETAG) && tinted_ < MAX)
                {
                    auto* colour = reinterpret_cast<std::uint32_t*>(record + RECORD_COLOUR);
                    tintIndex_[tinted_] = i;
                    tintColour_[tinted_] = *colour;
                    *colour = (*colour & 0xFF000000u) | g_groups[groupOf[which]].rgb.load(std::memory_order_relaxed);
                    ++tinted_;
                }
            }
        }

        // the hands: by part - its entity (a glove model, or the arms / sleeves); the bare hand's skin (bare_arm*.vmat) apart.
        // Neon: the part's neon material (its colour in it). Colour: the model is tinted (PaintHands), only its skin here -
        // the copy that keeps its own colour. (An animated model's draw takes no colour from the record.)
        if (hands > 0 && saved_ < MAX)
        {
            const int part = MatchOwner(record, handHandles, hands);

            if (part >= 0)
            {
                void** slot = reinterpret_cast<void**>(record + RECORD_MATERIAL);
                const char* name = MaterialNameSafe(*slot);
                const bool glove = handGlove[part];
                const int look = glove ? gloveLook : sleeveLook;
                void* replacement = nullptr;

                if (look == HAND_LOOK_FROST)
                {
                    if (!name || !std::strstr(name, "hidden"))
                        replacement = handFrost;   // the whole part iced over, the bare hand too
                }
                else if (name && std::strstr(name, "bare_arm"))
                {
                    if (look == 1 && !std::strstr(name, "hidden"))
                        replacement = SkinCopyFor(*slot);
                }
                else if (look == 2)
                {
                    replacement = glove ? gloveNeon : sleeveNeon;
                }

                if (replacement)
                {
                    index_[saved_] = i;
                    material_[saved_] = *slot;
                    *slot = replacement;
                    ++saved_;
                }
            }
        }

        if (tints > 0 && tinted_ < MAX)
        {
            const int which = MatchOwner(record, tintHandles, tints);

            if (which >= 0)
            {
                auto* colour = reinterpret_cast<std::uint32_t*>(record + RECORD_COLOUR);
                tintIndex_[tinted_] = i;
                tintColour_[tinted_] = *colour;
                *colour = (*colour & 0xFF000000u) | tintColours[which];   // its alpha kept
                ++tinted_;
            }
        }
    }

    records_ = base;
}

Neon::Swap::~Swap()
{
    for (int k = 0; k < saved_; ++k)
        *reinterpret_cast<void**>(records_ + static_cast<std::size_t>(index_[k]) * RECORD_SIZE + RECORD_MATERIAL) = material_[k];

    // backwards: a record coloured twice (the StatTrak body's neon, then its tint) gets its own colour back last
    for (int k = tinted_ - 1; k >= 0; --k)
        *reinterpret_cast<std::uint32_t*>(records_ + static_cast<std::size_t>(tintIndex_[k]) * RECORD_SIZE + RECORD_COLOUR) = tintColour_[k];
}
