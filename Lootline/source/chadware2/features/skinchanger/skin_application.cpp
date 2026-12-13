#include "skin_application.h"
#include "../../../patterns.h"
#include "econ_item_attribute_manager.h"
#include "item_schema.h"
#include "skinchanger.h"
#include "../../utils/entity_scan.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>
#include <excpt.h>
#include <Windows.h>

#include "../../config/config.h"
#include "../unboxer/unboxer.h"
#include "../../interfaces/interfaces.h"
#include "../../utils/memory/patternscan/patternscan.h"

#include <cs2/entity/C_BaseEntity/C_BaseEntity.h>
#include <cs2/entity/CCompositeMaterialOwner/CCompositeMaterialOwner.h>
#include <cs2/entity/C_CS2HudModelWeapon/C_CS2HudModelWeapon.h>
#include <cs2/hud/HudWeaponSelection.h>
#include <cs2/entity/C_EntityInstance/C_EntityInstance.h>
#include <cs2/entity/C_EconEntity/C_EconEntity.h>
#include <cs2/entity/C_CSWeaponBase/C_CSWeaponBase.h>
#include <cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h>

namespace
{
    constexpr int ITEM_QUALITY_NORMAL = 0;
    constexpr int ITEM_QUALITY_UNUSUAL = 3;
    constexpr int ITEM_QUALITY_STRANGE = 9;
    constexpr int ITEM_QUALITY_TOURNAMENT = 12;   // Souvenir

    using BuildModernWeaponSkinMaterialFn = void(__fastcall*)(C_EconItemView*, void*, std::int64_t, int, char, char, void*);
    using ReleaseCompositeMaterialsFn = void(__fastcall*)(CCompositeMaterialOwner*, bool);

    struct WeaponStickerState
    {
        std::uint16_t definitionIndex = 0;
        int effectiveCount = 0;
    };

    // CS2 does not clear the old sticker composite when the sticker list becomes
    // empty. Track the previous count so the native release is only used for N -> 0.
    std::unordered_map<std::uintptr_t, WeaponStickerState> g_WeaponStickerStates;

    int GetEffectiveStickerCount(const Config::item_skin_t& config)
    {
        int count = 0;

        for (const auto& sticker : config.stickers)
        {
            if (sticker.enabled && sticker.kit > 0)
                ++count;
        }

        return count;
    }

    bool UpdateStickerState(C_CSWeaponBase* weapon, C_EconItemView* item, int effectiveCount)
    {
        if (!weapon || !item)
            return false;

        const std::uintptr_t key = reinterpret_cast<std::uintptr_t>(weapon);
        const std::uint16_t definitionIndex = item->m_iItemDefinitionIndex();
        const auto it = g_WeaponStickerStates.find(key);

        bool finalStickerRemoved = false;

        if (it != g_WeaponStickerStates.end() && it->second.definitionIndex == definitionIndex)
            finalStickerRemoved = it->second.effectiveCount > 0 && effectiveCount == 0;

        g_WeaponStickerStates[key] = { definitionIndex, effectiveCount };
        return finalStickerRemoved;
    }

    ReleaseCompositeMaterialsFn GetReleaseCompositeMaterials()
    {
        const auto fn = M::ResolveCached([] { return reinterpret_cast<ReleaseCompositeMaterialsFn>(M::scan("client.dll", Patterns::ReleaseCompositeMaterials)); });
        return fn;
    }

    void ReleaseEntityCompositeMaterials(C_BaseEntity* entity, bool stampGeneration)
    {
        CCompositeMaterialOwner* owner = GetCompositeMaterialOwner(entity);
        if (!owner)
            return;

        const auto release = GetReleaseCompositeMaterials();

        if (!release)
            return;

        __try
        {
            release(owner, stampGeneration);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    int GetBaseQuality(SkinApplication::ItemKind kind)
    {
        return kind == SkinApplication::ItemKind::Knife ? ITEM_QUALITY_UNUSUAL : ITEM_QUALITY_NORMAL;
    }

    int GetDesiredQuality(const Config::item_skin_t& config, SkinApplication::ItemKind kind)
    {
        if (config.statTrakEnabled)
            return ITEM_QUALITY_STRANGE;

        // the quality is what the gun's name starts with ("Souvenir AWP | Dragon Lore"); knives / gloves have no Souvenirs
        return config.souvenir && kind == SkinApplication::ItemKind::Weapon ? ITEM_QUALITY_TOURNAMENT : GetBaseQuality(kind);
    }

    int GetDesiredStatTrak(const Config::item_skin_t& config)
    {
        return config.statTrakEnabled ? (std::max)(0, config.statTrakKills) : -1;
    }

    float GetDesiredWear(const Config::item_skin_t& config)
    {
        return std::clamp(config.wear, 0.0001f, 1.0f);
    }

    int GetDesiredSeed(const Config::item_skin_t& config)
    {
        return std::clamp(config.seed, 0, 1000);
    }

    // the first-person copy of `weapon` under this pawn's first-person arms
    C_BaseEntity* HudWeaponUnder(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn)
    {
        if (!weapon || !localPawn || !I::GameEntity || !I::GameEntity->Instance)
            return nullptr;

        const CBaseHandle armsHandle = localPawn->m_hHudModelArms();

        if (!armsHandle.valid())
            return nullptr;

        C_BaseEntity* hudArms = I::GameEntity->Instance->Get<C_BaseEntity>(armsHandle.index());

        if (!hudArms)
            return nullptr;

        CGameSceneNode* armsNode = hudArms->m_pGameSceneNode();

        if (!armsNode)
            return nullptr;

        for (CGameSceneNode* node = armsNode->GetChild(); node; node = node->GetNextSibling())
        {
            CEntityInstance* nodeOwner = node->GetOwner();

            if (!nodeOwner)
                continue;

            C_BaseEntity* hudEntity = reinterpret_cast<C_BaseEntity*>(nodeOwner);
            const CBaseHandle ownerHandle = hudEntity->m_hOwnerEntity();

            if (!ownerHandle.valid())
                continue;

            C_BaseEntity* ownerEntity = I::GameEntity->Instance->Get<C_BaseEntity>(ownerHandle.index());

            if (ownerEntity == weapon)
                return hudEntity;
        }

        return nullptr;
    }

    // Under your arms; else - you spectate its owner in first person (Lootline Online: another player's gun) - under
    // THEIR arms. Your own guns are always found the first way.
    C_BaseEntity* FindHudWeapon(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn)
    {
        if (C_BaseEntity* hud = HudWeaponUnder(weapon, localPawn))
            return hud;

        if (!weapon || !I::GameEntity || !I::GameEntity->Instance)
            return nullptr;

        const CBaseHandle ownerHandle = weapon->m_hOwnerEntity();
        C_BaseEntity* owner = ownerHandle.valid() ? I::GameEntity->Instance->Get<C_BaseEntity>(ownerHandle.index()) : nullptr;

        if (!owner || owner == localPawn)
            return nullptr;

        if (C_BaseEntity* hud = HudWeaponUnder(weapon, static_cast<C_CSPlayerPawn*>(owner)))
            return hud;

        // under no arms we know: any first-person gun that is this gun's copy
        struct Context
        {
            C_BaseEntity* weapon;
            C_BaseEntity* hud;
        } context{ weapon, nullptr };

        EntityScan::ForEach(1, EntityScan::ALL_LAST, [](void* raw, int, void* entity, const char* designer)
        {
            auto* context = static_cast<Context*>(raw);

            if (!EntityScan::Named(designer, "cs2_hudmodel_weapon"))
                return true;

            const CBaseHandle handle = static_cast<C_BaseEntity*>(entity)->m_hOwnerEntity();

            if (handle.valid() && I::GameEntity->Instance->Get<C_BaseEntity>(handle.index()) == context->weapon)
            {
                context->hud = static_cast<C_BaseEntity*>(entity);
                return false;
            }

            return true;
        }, &context);

        return context.hud;
    }

    std::uintptr_t FindHudElement(const char* name)
    {
        using Fn = std::uintptr_t(__fastcall*)(const char*);

        const auto fn = M::ResolveCached([] { return reinterpret_cast<Fn>(M::scan("client.dll", Patterns::FindHudElement)); });
        return fn ? fn(name) : 0;
    }

    void ClearHudWeaponIconAtIndex(std::uintptr_t hudWeapons, std::int32_t index, std::int64_t unknown)
    {
        const auto callAddress = M::ResolveCached([] { return M::scan("client.dll", Patterns::ClearHudWeapon); });

        if (!callAddress)
            return;

        using Fn = std::int64_t(__fastcall*)(std::uintptr_t, std::int32_t, std::int64_t);

        const auto fn = reinterpret_cast<Fn>(reinterpret_cast<std::uintptr_t>(callAddress) + 5 + *reinterpret_cast<std::int32_t*>(callAddress + 1));

        fn(hudWeapons, index, unknown);
    }

    BuildModernWeaponSkinMaterialFn GetBuildModernWeaponSkinMaterial()
    {
        const auto fn = M::ResolveCached([] { return reinterpret_cast<BuildModernWeaponSkinMaterialFn>(M::scan("client.dll", Patterns::BuildModernSkin)); });
        return fn;
    }

    void BuildModernWeaponSkinMaterial(C_EconItemView* item, void* model)
    {
        if (!item || !model)
            return;

        const auto fn = GetBuildModernWeaponSkinMaterial();

        if (fn)
            fn(item, model, 0, 2048, 0, 0, nullptr);
    }

    void SetCustomName(C_EconItemView* item, const std::string& name)
    {
        if (!item)
            return;

        char* customName = item->m_szCustomName();

        if (!customName)
            return;

        if (name.empty())
        {
            customName[0] = '\0';
            return;
        }

        strncpy_s(customName, 161, name.c_str(), _TRUNCATE);
    }

    std::uint64_t GetMeshMask(int paintKit)
    {
        const PaintKitInfo* paintKitInfo = Skins::g_ItemSchema.GetPaintKit(paintKit);
        return paintKitInfo && paintKitInfo->usesOldModel ? 2ULL : 1ULL;
    }

    void SetMeshGroup(C_BaseEntity* entity, std::uint64_t meshMask)
    {
        if (!entity)
            return;

        if (CGameSceneNode* sceneNode = entity->m_pGameSceneNode())
            sceneNode->SetMeshGroupMask(meshMask);
    }

    // The entity's mesh group mask (its skeleton's model state), 0 if unreadable.
    std::uint64_t ReadMeshGroup(C_BaseEntity* entity)
    {
        const std::uint32_t modelState = SchemaFinder::GetCached<hash_32_fnv1a_const("CSkeletonInstance->m_modelState")>();
        const std::uint32_t mask = SchemaFinder::GetCached<hash_32_fnv1a_const("CModelState->m_MeshGroupMask")>();
        CGameSceneNode* node = entity ? entity->m_pGameSceneNode() : nullptr;

        if (!node || !modelState || !mask)
            return 0;

        return *reinterpret_cast<const std::uint64_t*>(reinterpret_cast<const std::uint8_t*>(node) + modelState + mask);
    }

    void ApplyWeaponMaterial(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, std::uint64_t meshMask, bool finalStickerRemoved, bool replacementCompositeExpected)
    {
        C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

        if (finalStickerRemoved)
        {
            // If a paint kit remains, clear the old composite ownership without running
            // the derived empty-material callback. The replacement paint-only composite
            // is built immediately below, avoiding a transient stock-material reapply.
            // The HUD model has its own owner and must be cleared separately on N -> 0.
            const bool stampGeneration = !replacementCompositeExpected;
            ReleaseEntityCompositeMaterials(weapon, stampGeneration);
            ReleaseEntityCompositeMaterials(hudWeapon, stampGeneration);
        }

        SetMeshGroup(weapon, meshMask);
        SetMeshGroup(hudWeapon, meshMask);

        BuildModernWeaponSkinMaterial(item, weapon);

        if (hudWeapon)
            BuildModernWeaponSkinMaterial(item, hudWeapon);
    }

    void ApplyKnifeMaterial(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, std::uint64_t meshMask)
    {
        SetMeshGroup(weapon, meshMask);
        BuildModernWeaponSkinMaterial(item, weapon);

        C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

        SetMeshGroup(hudWeapon, meshMask);

        if (hudWeapon)
            BuildModernWeaponSkinMaterial(item, hudWeapon);

    }

    // CS2's name tag on the gun (Patterns::AddNametagEntity: the nametag model on the gun's "nametag" attachment; the
    // first-person gun copies it by itself). It reads the item's custom name: the same name already on = nothing, another
    // = the old tag replaced, none = the tag taken off. So it's called after every apply / default, once the mesh is set.
    using AddNametagFn = char(__fastcall*)(C_BaseEntity*, C_EconItemView*);

    AddNametagFn GetAddNametag()
    {
        const auto fn = M::ResolveCached([] { return reinterpret_cast<AddNametagFn>(M::scan("client.dll", Patterns::AddNametagEntity)); });
        return fn;
    }

    void UpdateNametag(C_BaseEntity* weapon, C_EconItemView* item)
    {
        const AddNametagFn addNametag = GetAddNametag();

        if (!addNametag || !weapon || !item)
            return;

        __try
        {
            addNametag(weapon, item);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }
}

namespace
{
    constexpr const char* KEYCHAIN_MODULE = "keychain_module";      // the charm entity AddKeyChainEntity makes
    constexpr const char* HUD_ADDON = "cs2_hudmodel_addon";        // a first-person model part (its charm copy too)
    constexpr int MAX_KEYCHAINS = 16;
    constexpr int MAX_ENTITY_INDEX = 0x7FFE;   // networked 0..0x3FFF, client-side (charms are) 0x4000 and up

    // entity -> m_pEntity (CEntityIdentity*, +0x10) -> m_designerName (+0x20, a CUtlSymbolLarge = the text itself)
    bool IsDesigner(const void* entity, const char* expected)
    {
        __try
        {
            const auto* identity = *reinterpret_cast<const std::uint8_t* const*>(static_cast<const std::uint8_t*>(entity) + 0x10);
            if (!identity)
                return false;

            const char* name = *reinterpret_cast<const char* const*>(identity + 0x20);
            return name && std::strcmp(name, expected) == 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // CEntityIdentity::m_EHandle (+0x10) & 0x7FFF; -1 = unreadable
    int EntityIndex(const void* entity)
    {
        __try
        {
            const auto* identity = *reinterpret_cast<const std::uint8_t* const*>(static_cast<const std::uint8_t*>(entity) + 0x10);
            return identity ? static_cast<int>(*reinterpret_cast<const std::uint32_t*>(identity + 0x10) & ENT_ENTRY_MASK) : -1;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return -1;
        }
    }

    std::uint32_t ReadU32(const void* base, std::uint32_t offset)
    {
        if (!base || offset == 0)
            return 0;

        __try
        {
            return *reinterpret_cast<const std::uint32_t*>(static_cast<const std::uint8_t*>(base) + offset);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0;
        }
    }

    void* ReadPointer(const void* base, std::uint32_t offset)
    {
        if (!base || offset == 0)
            return nullptr;

        __try
        {
            return *reinterpret_cast<void* const*>(static_cast<const std::uint8_t*>(base) + offset);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return nullptr;
        }
    }

    std::uint32_t KeychainDefinitionOffset() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_KeychainModule->m_nKeychainDefID")>(); }
    std::uint32_t KeychainSeedOffset() { return SchemaFinder::GetCached<hash_32_fnv1a_const("C_KeychainModule->m_nKeychainSeed")>(); }
    std::uint32_t SceneParentOffset() { return SchemaFinder::GetCached<hash_32_fnv1a_const("CGameSceneNode->m_pParent")>(); }

    // `node` is the gun's scene node or hangs under it (a few parents up).
    bool UnderNode(CGameSceneNode* node, CGameSceneNode* root)
    {
        for (int depth = 0; node && depth < 5; ++depth)
        {
            if (node == root)
                return true;

            node = static_cast<CGameSceneNode*>(ReadPointer(node, SceneParentOffset()));
        }

        return false;
    }

    // A charm entity belongs to this gun: the gun owns it, or it hangs under the gun's scene node.
    bool OnGun(C_BaseEntity* entity, C_BaseEntity* weapon, CGameSceneNode* weaponNode, bool* owned = nullptr, bool* parented = nullptr)
    {
        const CBaseHandle owner = entity->m_hOwnerEntity();
        const bool byOwner = owner.valid() && I::GameEntity->Instance->Get<C_BaseEntity>(owner.index()) == weapon;
        const bool byParent = weaponNode && UnderNode(entity->m_pGameSceneNode(), weaponNode);

        if (owned)
            *owned = byOwner;
        if (parented)
            *parented = byParent;

        return byOwner || byParent;
    }

    // Every charm entity on this gun, wherever CS2 hung it. A whole entity-list pass (~32k cheap lookups): only when a
    // charm is put on / checked (at most once a second per gun).
    int CollectWorldKeychains(C_BaseEntity* weapon, C_BaseEntity* (&out)[MAX_KEYCHAINS])
    {
        if (!weapon || !I::GameEntity || !I::GameEntity->Instance)
            return 0;

        CGameSceneNode* weaponNode = weapon->m_pGameSceneNode();
        int count = 0;

        static std::vector<EntityScan::Found> charms;
        EntityScan::Collect(0, EntityScan::ALL_LAST, [](const char* designer) { return EntityScan::Named(designer, KEYCHAIN_MODULE); }, charms);

        for (const EntityScan::Found& found : charms)
        {
            if (count >= MAX_KEYCHAINS)
                break;

            auto* entity = static_cast<C_BaseEntity*>(found.entity);

            if (entity != weapon && OnGun(entity, weapon, weaponNode))
                out[count++] = entity;
        }

        return count;
    }
}

namespace
{
    struct GlowOffsets
    {
        std::uint32_t glow = 0;       // C_BaseModelEntity::m_Glow (CGlowProperty)
        std::uint32_t color = 0;      // its m_glowColorOverride (Color)
        std::uint32_t type = 0;       // m_iGlowType
        std::uint32_t glowing = 0;    // m_bGlowing
    };

    using GlowTypeChangedFn = void(__fastcall*)(void* glowProperty);
    using ColorChangedFn = void(__fastcall*)(void* entity);

    // The whole charm in a colour: its render colour (C_BaseModelEntity::m_clrRender, bytes R, G, B - the alpha is left
    // alone, it's the charm's see-through) and the game's "colour changed", which puts it on the model. Returns what the
    // charm had before (to put back). SEH only.
    bool PaintModel(void* entity, std::uint32_t offset, std::uint32_t rgb, ColorChangedFn colorChanged, std::uint32_t* previous)
    {
        __try
        {
            auto* colour = reinterpret_cast<std::uint8_t*>(static_cast<std::uint8_t*>(entity) + offset);

            if (previous)
                std::memcpy(previous, colour, 4);

            colour[0] = static_cast<std::uint8_t>(rgb & 0xFF);
            colour[1] = static_cast<std::uint8_t>((rgb >> 8) & 0xFF);
            colour[2] = static_cast<std::uint8_t>((rgb >> 16) & 0xFF);
            colorChanged(entity);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // SEH only: the entity comes from the game. registerIt: the glow type set (3 = the outline the game uses for
    // teammates / items, 0 = none) and the game's "glow type changed" run - it puts the entity in the glow manager's
    // list (or takes it out). Each frame after that only the colour.
    bool WriteGlow(void* entity, const GlowOffsets& at, bool on, std::uint32_t rgba, bool registerIt, GlowTypeChangedFn typeChanged)
    {
        __try
        {
            auto* glow = static_cast<std::uint8_t*>(entity) + at.glow;
            *reinterpret_cast<std::uint32_t*>(glow + at.color) = rgba;

            if (registerIt)
            {
                *reinterpret_cast<std::int32_t*>(glow + at.type) = on ? 3 : 0;
                if (typeChanged)
                    typeChanged(glow);
                *reinterpret_cast<bool*>(glow + at.glowing) = on;
            }

            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    struct LitCharm
    {
        int index = 0;
        void* entity = nullptr;
        std::uint32_t originalColour = 0xFFFFFFFFu;   // its m_clrRender before (white)
        std::uint32_t paintedColour = 0;              // what it was last given
        bool painted = false;
        bool outlined = false;                        // CS2's glow outline on it (the neon look; a recolour has none)
    };

    std::vector<LitCharm> g_litCharms;              // glowing now (dark again when they leave the gun / it's off)
    LitCharm g_hudCharm;                            // the first-person copy (HudCharmOrigin), entity null = none
    C_BaseEntity* g_glowLogged = nullptr;           // the gun the last "charm glow:" log line was about
    C_BaseEntity* g_glowWeapon = nullptr;
    std::vector<LitCharm> g_glowWorldCharms;        // the gun's world charms (a whole-list pass, once a second)
    ULONGLONG g_glowScanAt = 0;
}

void SkinApplication::GlowCharms(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn, bool on, std::uint32_t rgba, bool outline)
{
    GlowOffsets at;
    at.glow = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BaseModelEntity->m_Glow")>();
    at.color = SchemaFinder::GetCached<hash_32_fnv1a_const("CGlowProperty->m_glowColorOverride")>();
    at.type = SchemaFinder::GetCached<hash_32_fnv1a_const("CGlowProperty->m_iGlowType")>();
    at.glowing = SchemaFinder::GetCached<hash_32_fnv1a_const("CGlowProperty->m_bGlowing")>();

    const auto typeChanged = M::ResolveCached([] { return reinterpret_cast<GlowTypeChangedFn>(M::scan("client.dll", Patterns::GlowTypeChanged)); });
    const auto colorChanged = M::ResolveCached([] { return reinterpret_cast<ColorChangedFn>(M::scan("client.dll", Patterns::ModelColorChanged)); });
    const std::uint32_t renderColour = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BaseModelEntity->m_clrRender")>();

    if (!at.glow || !at.color || !at.type || !at.glowing || !typeChanged || !I::GameEntity || !I::GameEntity->Instance)
        return;

    std::vector<LitCharm> now;
    g_hudCharm = {};

    if (on && weapon)
    {
        const ULONGLONG tick = GetTickCount64();

        if (weapon != g_glowWeapon || tick >= g_glowScanAt)
        {
            g_glowWeapon = weapon;
            g_glowScanAt = tick + 1000;
            g_glowWorldCharms.clear();

            C_BaseEntity* found[MAX_KEYCHAINS]{};
            const int count = CollectWorldKeychains(weapon, found);

            for (int i = 0; i < count; ++i)
                g_glowWorldCharms.push_back({ EntityIndex(found[i]), found[i] });
        }

        for (const LitCharm& charm : g_glowWorldCharms)
            if (charm.index >= 0 && I::GameEntity->Instance->Get<C_BaseEntity>(charm.index) == charm.entity)
                now.push_back(charm);

        // the first-person model's charm: its "keychain" addon
        using AddonDictFindFn = std::uint32_t(__fastcall*)(HudAddonDictionary*, const char*, std::uint32_t, bool*);
        const auto findAddon = M::ResolveCached([] { return reinterpret_cast<AddonDictFindFn>(M::scan("client.dll", Patterns::FindHudKeychainAddon)); });

        if (C_BaseEntity* hudWeapon = findAddon ? FindHudWeapon(weapon, localPawn) : nullptr)
        {
            constexpr std::uint32_t KEYCHAIN_HASH = 0x0AA5272A;
            auto* hud = reinterpret_cast<HudWeaponAddonLayout*>(hudWeapon);
            const std::uint32_t slot = findAddon(&hud->addons, "keychain", KEYCHAIN_HASH, nullptr);

            if (slot != INVALID_EHANDLE_INDEX && slot < hud->addons.Capacity() && hud->addons.entries && hud->addons.entries[slot].entityHandle.valid())
            {
                const int index = hud->addons.entries[slot].entityHandle.index();

                if (C_BaseEntity* addon = I::GameEntity->Instance->Get<C_BaseEntity>(index))
                {
                    now.push_back({ index, addon });
                    g_hudCharm = { index, addon };
                }
            }
        }
    }
    else
    {
        g_glowWeapon = nullptr;
        g_glowWorldCharms.clear();
    }

    // the ones that left: dark (only if they're still the same entity)
    for (const LitCharm& old : g_litCharms)
    {
        const bool still = std::any_of(now.begin(), now.end(), [&](const LitCharm& charm) { return charm.entity == old.entity; });

        if (!still && I::GameEntity->Instance->Get<C_BaseEntity>(old.index) == old.entity)
        {
            if (old.outlined)
                WriteGlow(old.entity, at, false, 0, true, typeChanged);

            if (old.painted && colorChanged && renderColour)   // its own colour back
                PaintModel(old.entity, renderColour, old.originalColour & 0xFFFFFF, colorChanged, nullptr);
        }
    }

    for (LitCharm& charm : now)
    {
        const auto before = std::find_if(g_litCharms.begin(), g_litCharms.end(), [&](const LitCharm& old) { return old.entity == charm.entity; });
        const bool lit = before != g_litCharms.end();
        const bool wasOutlined = lit && before->outlined;

        // the outline: into the glow manager's list when it starts (a new charm, or the look turned to neon), out of it when
        // it stops (the look turned to a recolour); while on, only its colour
        if (outline || wasOutlined)
            WriteGlow(charm.entity, at, outline, outline ? rgba : 0, outline != wasOutlined, typeChanged);

        charm.outlined = outline;

        if (lit)
        {
            charm.originalColour = before->originalColour;
            charm.paintedColour = before->paintedColour;
            charm.painted = before->painted;
        }

        // the whole charm in the glow colour, darker with the brightness (the neon material glows with this tint), only
        // when it changes: the callback updates the model
        const std::uint32_t alpha = (rgba >> 24) & 0xFF;
        const auto channel = [&](int shift) { return ((((rgba >> shift) & 0xFF) * alpha + 127) / 255) << shift; };
        const std::uint32_t rgb = channel(0) | channel(8) | channel(16);

        if (colorChanged && renderColour && (!charm.painted || charm.paintedColour != rgb))
        {
            std::uint32_t previous = 0;

            if (PaintModel(charm.entity, renderColour, rgb, colorChanged, charm.painted ? nullptr : &previous))
            {
                if (!charm.painted)
                    charm.originalColour = previous;
                charm.paintedColour = rgb;
                charm.painted = true;
            }
        }
    }

    // what a new gun has: one log line (the user's test: "it doesn't glow" - this says what was there to light)
    if (on && weapon && weapon != g_glowLogged)
    {
        g_glowLogged = weapon;
        char line[160];
        snprintf(line, sizeof(line), "charm glow: %d charm(s) on the gun in the world, first-person copy %s",
            static_cast<int>(g_glowWorldCharms.size()), g_hudCharm.entity ? "found" : "NOT found");
        Unboxer::LogLine(line);
    }
    else if (!on)
    {
        g_glowLogged = nullptr;
    }

    g_litCharms.swap(now);
}

namespace
{
    bool ReadOrigin(const void* node, std::uint32_t offset, float out[3])
    {
        __try
        {
            std::memcpy(out, static_cast<const std::uint8_t*>(node) + offset, sizeof(float) * 3);
            return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }
}

namespace
{
    // SEH only: the entity's handle (its identity's +0x10: index | serial << 15)
    std::uint32_t HandleOf(const void* entity)
    {
        __try
        {
            const auto* identity = *reinterpret_cast<const std::uint8_t* const*>(static_cast<const std::uint8_t*>(entity) + 0x10);
            return identity ? *reinterpret_cast<const std::uint32_t*>(identity + 0x10) : 0xFFFFFFFFu;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return 0xFFFFFFFFu;
        }
    }
}

int SkinApplication::LitCharmHandles(std::uint32_t* out, int max)
{
    int count = 0;

    for (const LitCharm& charm : g_litCharms)
    {
        if (count >= max)
            break;

        if (const std::uint32_t handle = HandleOf(charm.entity); handle != 0xFFFFFFFFu && handle != 0)
            out[count++] = handle;
    }

    return count;
}

namespace
{
    struct FinishedEntity
    {
        int index = 0;
        void* entity = nullptr;
        std::uint32_t original = 0xFFFFFFFFu;   // its m_clrRender before
        std::uint32_t painted = 0;
        bool done = false;
    };

    std::vector<FinishedEntity> g_finished;
}

int SkinApplication::FinishWeapon(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn, std::uint32_t rgb, std::uint32_t* handles, int max)
{
    const auto colorChanged = M::ResolveCached([] { return reinterpret_cast<ColorChangedFn>(M::scan("client.dll", Patterns::ModelColorChanged)); });
    const std::uint32_t renderColour = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BaseModelEntity->m_clrRender")>();

    if (!I::GameEntity || !I::GameEntity->Instance)
        return 0;

    std::vector<FinishedEntity> now;

    if (weapon)
    {
        now.push_back({ EntityIndex(weapon), weapon });

        if (C_BaseEntity* hud = FindHudWeapon(weapon, localPawn))
            now.push_back({ EntityIndex(hud), hud });
    }

    // the ones that left (another gun, off): their own colour back - if they're still that entity
    for (const FinishedEntity& old : g_finished)
    {
        const bool still = std::any_of(now.begin(), now.end(), [&](const FinishedEntity& e) { return e.entity == old.entity; });

        if (!still && old.done && colorChanged && renderColour && I::GameEntity->Instance->Get<C_BaseEntity>(old.index) == old.entity)
            PaintModel(old.entity, renderColour, old.original & 0xFFFFFF, colorChanged, nullptr);
    }

    for (FinishedEntity& entity : now)
    {
        const auto before = std::find_if(g_finished.begin(), g_finished.end(), [&](const FinishedEntity& e) { return e.entity == entity.entity; });

        if (before != g_finished.end())
        {
            entity.original = before->original;
            entity.painted = before->painted;
            entity.done = before->done;
        }

        if (colorChanged && renderColour && (!entity.done || entity.painted != rgb))
        {
            std::uint32_t previous = 0;

            if (PaintModel(entity.entity, renderColour, rgb, colorChanged, entity.done ? nullptr : &previous))
            {
                if (!entity.done)
                    entity.original = previous;
                entity.painted = rgb;
                entity.done = true;
            }
        }
    }

    g_finished.swap(now);

    int count = 0;

    for (const FinishedEntity& entity : g_finished)
    {
        if (count >= max)
            break;

        if (const std::uint32_t handle = HandleOf(entity.entity); handle != 0xFFFFFFFFu && handle != 0)
            handles[count++] = handle;
    }

    return count;
}

bool SkinApplication::HudCharmOrigin(float out[3])
{
    const std::uint32_t originOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("CGameSceneNode->m_vecAbsOrigin")>();

    if (!g_hudCharm.entity || !originOffset || !I::GameEntity || !I::GameEntity->Instance ||
        I::GameEntity->Instance->Get<C_BaseEntity>(g_hudCharm.index) != g_hudCharm.entity)
        return false;

    CGameSceneNode* node = static_cast<C_BaseEntity*>(g_hudCharm.entity)->m_pGameSceneNode();
    return node && ReadOrigin(node, originOffset, out);
}

int SkinApplication::RemoveWorldKeychains(C_BaseEntity* weapon)
{
    using RemoveNowFn = void(__fastcall*)(C_BaseEntity*);
    const auto removeNow = M::ResolveCached([] { return reinterpret_cast<RemoveNowFn>(M::scan("client.dll", Patterns::RemoveKeychainModule)); });

    if (!removeNow)
        return 0;

    C_BaseEntity* found[MAX_KEYCHAINS]{};
    const int count = CollectWorldKeychains(weapon, found);

    for (int i = 0; i < count; ++i)
        removeNow(found[i]);

    return count;
}

int SkinApplication::WorldKeychains(C_BaseEntity* weapon, int& firstDefinition)
{
    firstDefinition = 0;
    C_BaseEntity* found[MAX_KEYCHAINS]{};
    const int count = CollectWorldKeychains(weapon, found);

    if (count > 0)
        firstDefinition = static_cast<int>(ReadU32(found[0], KeychainDefinitionOffset()));

    return count;
}

std::string SkinApplication::DescribeKeychains(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn)
{
    if (!weapon || !I::GameEntity || !I::GameEntity->Instance)
        return "no gun";

    std::string text = "charm entities on the gun:";
    char part[192]{};
    CGameSceneNode* weaponNode = weapon->m_pGameSceneNode();
    int total = 0;
    int onGun = 0;

    static std::vector<EntityScan::Found> charms;
    EntityScan::Collect(0, EntityScan::ALL_LAST, [](const char* designer) { return EntityScan::Named(designer, KEYCHAIN_MODULE); }, charms);

    for (const EntityScan::Found& found : charms)
    {
        const int index = found.index;
        auto* entity = static_cast<C_BaseEntity*>(found.entity);

        if (entity == weapon)
            continue;

        ++total;
        bool owned = false;
        bool parented = false;

        if (!OnGun(entity, weapon, weaponNode, &owned, &parented))
            continue;   // another player's charm: only counted

        ++onGun;
        snprintf(part, sizeof(part), " [#%d charm %u seed %u, owner %s, hangs %s]", index,
            ReadU32(entity, KeychainDefinitionOffset()), ReadU32(entity, KeychainSeedOffset()),
            owned ? "gun" : "other", parented ? "on gun" : "elsewhere");
        text += part;
    }

    snprintf(part, sizeof(part), " = %d on this gun, %d in the game", onGun, total);
    text += part;

    // first person: the gun's HUD model, its "keychain" addon, and every addon hanging on it
    C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

    if (!hudWeapon)
        return text + "; first-person model: not found";

    using AddonDictFindFn = std::uint32_t(__fastcall*)(HudAddonDictionary*, const char*, std::uint32_t, bool*);
    const auto findAddon = M::ResolveCached([] { return reinterpret_cast<AddonDictFindFn>(M::scan("client.dll", Patterns::FindHudKeychainAddon)); });
    auto* hud = reinterpret_cast<HudWeaponAddonLayout*>(hudWeapon);
    int dictionaryAddon = -1;

    if (findAddon)
    {
        constexpr std::uint32_t KEYCHAIN_HASH = 0x0AA5272A;
        const std::uint32_t slot = findAddon(&hud->addons, "keychain", KEYCHAIN_HASH, nullptr);

        if (slot != INVALID_EHANDLE_INDEX && slot < hud->addons.Capacity() && hud->addons.entries && hud->addons.entries[slot].entityHandle.valid())
            dictionaryAddon = hud->addons.entries[slot].entityHandle.index();
    }

    snprintf(part, sizeof(part), "; first-person model #%d, its charm addon #%d, state %u, addons hanging on it:",
        EntityIndex(hudWeapon), dictionaryAddon, static_cast<unsigned>(hud->keychainState));
    text += part;

    if (CGameSceneNode* hudNode = hudWeapon->m_pGameSceneNode())
    {
        int shown = 0;

        for (CGameSceneNode* child = hudNode->GetChild(); child && shown < 24; child = child->GetNextSibling(), ++shown)
        {
            CEntityInstance* owner = child->GetOwner();

            if (!owner || !IsDesigner(owner, HUD_ADDON))
                continue;

            snprintf(part, sizeof(part), " #%d", EntityIndex(owner));
            text += part;
        }
    }

    return text;
}

namespace
{
    using AnimGraphRebuildFn = void(__fastcall*)(void* controller, std::uint8_t mode);

    bool CallAnimGraphRebuild(AnimGraphRebuildFn rebuild, void* controller)
    {
        __try
        {
            rebuild(controller, 2);   // 2: what the recipe passes (0xFF would mean "the controller's own mode")
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }
}

const char* SkinApplication::RebuildHudAnimGraph(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn)
{
    const auto rebuild = M::ResolveCached([] { return reinterpret_cast<AnimGraphRebuildFn>(M::scan("client.dll", Patterns::AnimGraphRebuild)); });

    if (!rebuild)
        return "signature AnimGraphRebuild not found";

    C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

    if (!hudWeapon || !IsDesigner(hudWeapon, "cs2_hudmodel_weapon"))
        return "first-person model not found";

    // hud weapon -> m_CBodyComponent -> m_animationController (embedded) -> m_pGraphInstanceAG2
    const std::uint32_t bodyOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BaseEntity->m_CBodyComponent")>();
    const std::uint32_t controllerOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("CBodyComponentBaseAnimGraph->m_animationController")>();
    const std::uint32_t graphOffset = SchemaFinder::GetCached<hash_32_fnv1a_const("CBaseAnimGraphController->m_pGraphInstanceAG2")>();

    if (!bodyOffset || !controllerOffset || !graphOffset)
        return "schema fields not found";

    void* body = ReadPointer(hudWeapon, bodyOffset);

    if (!body)
        return "no body component";

    void* controller = static_cast<std::uint8_t*>(body) + controllerOffset;

    if (!ReadPointer(controller, graphOffset))
        return "no animation graph yet";

    return CallAnimGraphRebuild(rebuild, controller) ? "" : "rebuild faulted";
}

C_BaseEntity* SkinApplication::HudWeaponOf(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn)
{
    return FindHudWeapon(weapon, localPawn);
}

std::uint32_t SkinApplication::HandleOfEntity(C_BaseEntity* entity)
{
    return entity ? HandleOf(entity) : 0xFFFFFFFFu;
}

namespace
{
    struct PaintedPart
    {
        void* entity = nullptr;
        int index = -1;
        std::uint32_t original = 0;   // its m_clrRender before (bytes R, G, B, A)
        std::uint32_t painted = 0xFFFFFFFFu;
    };

    std::vector<PaintedPart> g_paintedHands;   // game thread
}

void SkinApplication::PaintHands(C_CSPlayerPawn* localPawn, bool paintGloves, std::uint32_t gloveRgb, bool paintSleeves, std::uint32_t sleeveRgb)
{
    const auto colorChanged = M::ResolveCached([] { return reinterpret_cast<ColorChangedFn>(M::scan("client.dll", Patterns::ModelColorChanged)); });
    const std::uint32_t renderColour = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BaseModelEntity->m_clrRender")>();

    if (!colorChanged || !renderColour || !I::GameEntity || !I::GameEntity->Instance)
        return;

    // the parts now: the arms and what hangs on them (not the first-person gun)
    std::vector<std::pair<C_BaseEntity*, int>> parts;

    if (localPawn && (paintGloves || paintSleeves))
    {
        const CBaseHandle armsHandle = localPawn->m_hHudModelArms();
        C_BaseEntity* arms = armsHandle.valid() ? I::GameEntity->Instance->Get<C_BaseEntity>(armsHandle.index()) : nullptr;

        if (arms)
        {
            parts.emplace_back(arms, armsHandle.index());

            if (CGameSceneNode* node = arms->m_pGameSceneNode())
                for (CGameSceneNode* child = node->GetChild(); child && parts.size() < 8; child = child->GetNextSibling())
                {
                    CEntityInstance* owner = child->GetOwner();

                    if (owner && owner != reinterpret_cast<CEntityInstance*>(arms) && !IsDesigner(owner, "cs2_hudmodel_weapon"))
                        parts.emplace_back(reinterpret_cast<C_BaseEntity*>(owner), EntityIndex(owner));
                }
        }
    }

    // the ones painted before that are gone or shouldn't be painted any more: their own colour back
    for (PaintedPart& old : g_paintedHands)
    {
        const bool still = std::any_of(parts.begin(), parts.end(), [&](const auto& p) { return p.first == old.entity; });

        if (!still && old.index >= 0 && I::GameEntity->Instance->Get<C_BaseEntity>(old.index) == old.entity)
            PaintModel(old.entity, renderColour, old.original & 0xFFFFFF, colorChanged, nullptr);
    }

    std::vector<PaintedPart> now;

    for (const auto& [entity, index] : parts)
    {
        const char* model = SkinChanger::ModelNameOf(entity);
        const bool glove = model && std::strstr(model, "glove");
        const bool paint = glove ? paintGloves : paintSleeves;
        const std::uint32_t rgb = (glove ? gloveRgb : sleeveRgb) & 0xFFFFFFu;

        PaintedPart part;
        part.entity = entity;
        part.index = index;

        const auto before = std::find_if(g_paintedHands.begin(), g_paintedHands.end(), [&](const PaintedPart& p) { return p.entity == entity; });
        const bool had = before != g_paintedHands.end();

        if (had)
            part = *before;

        if (paint)
        {
            if (!had || part.painted != rgb)
            {
                std::uint32_t previous = 0;

                if (PaintModel(entity, renderColour, rgb, colorChanged, had ? nullptr : &previous))
                {
                    if (!had)
                        part.original = previous;
                    part.painted = rgb;
                }
            }

            now.push_back(part);
        }
        else if (had)
        {
            PaintModel(entity, renderColour, part.original & 0xFFFFFF, colorChanged, nullptr);
        }
    }

    g_paintedHands.swap(now);
}

int SkinApplication::HudArmsHandles(C_CSPlayerPawn* localPawn, std::uint32_t* out, int max, bool* gloves)
{
    const auto isGlove = [](void* entity)
    {
        const char* model = SkinChanger::ModelNameOf(static_cast<C_BaseEntity*>(entity));
        return model && std::strstr(model, "glove") != nullptr;
    };

    if (!localPawn || !out || max <= 0 || !I::GameEntity || !I::GameEntity->Instance)
        return 0;

    const CBaseHandle armsHandle = localPawn->m_hHudModelArms();
    C_BaseEntity* arms = armsHandle.valid() ? I::GameEntity->Instance->Get<C_BaseEntity>(armsHandle.index()) : nullptr;

    if (!arms)
        return 0;

    int count = 0;

    if (const std::uint32_t handle = HandleOf(arms); handle != 0xFFFFFFFFu && handle != 0)
    {
        if (gloves)
            gloves[count] = isGlove(arms);
        out[count++] = handle;
    }

    // the parts on the arms (the gloves...), not the first-person gun (nor what hangs on it)
    if (CGameSceneNode* node = arms->m_pGameSceneNode())
        for (CGameSceneNode* child = node->GetChild(); child && count < max; child = child->GetNextSibling())
        {
            CEntityInstance* owner = child->GetOwner();

            if (!owner || owner == reinterpret_cast<CEntityInstance*>(arms) || IsDesigner(owner, "cs2_hudmodel_weapon"))
                continue;

            if (const std::uint32_t handle = HandleOf(owner); handle != 0xFFFFFFFFu && handle != 0)
            {
                if (gloves)
                    gloves[count] = isGlove(owner);
                out[count++] = handle;
            }
        }

    return count;
}

bool SkinApplication::FitModelToPaint(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, int paintKit)
{
    if (!weapon || !item || paintKit <= 0)
        return false;

    const std::uint64_t meshMask = GetMeshMask(paintKit);
    C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);
    const std::uint64_t worldMask = ReadMeshGroup(weapon);
    const std::uint64_t hudMask = hudWeapon ? ReadMeshGroup(hudWeapon) : 0;
    const bool fitWorld = worldMask != 0 && worldMask != meshMask;
    const bool fitHud = hudMask != 0 && hudMask != meshMask;

    // only the mesh: the game's own skin material fits either (the lineups put the old mesh back the same way). Rebuilding
    // it here made a request identical to the game's, which waited for it - the friend's guns flashed and went default.
    if (fitWorld)
        SetMeshGroup(weapon, meshMask);

    if (fitHud)
        SetMeshGroup(hudWeapon, meshMask);

    return fitWorld || fitHud;
}

bool SkinApplication::RebuildHudKeychainAddon(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn)
{
    C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

    if (!hudWeapon || !weapon || !I::GameEntity || !I::GameEntity->Instance)
        return false;

    constexpr std::uint32_t KEYCHAIN_HASH = 0x0AA5272A; // Native dictionary hash of "keychain".
    using AddonDictFindFn = std::uint32_t(__fastcall*)(HudAddonDictionary*, const char*, std::uint32_t, bool*);
    using UtilRemoveFn = void(__fastcall*)(C_BaseEntity*);

    const auto findAddon = M::ResolveCached([] { return reinterpret_cast<AddonDictFindFn>(M::scan("client.dll", Patterns::FindHudKeychainAddon)); });

    const auto utilRemove = M::ResolveCached([] { return reinterpret_cast<UtilRemoveFn>(M::scan("client.dll", Patterns::RemoveHudKeychainAddon)); });

    if (!findAddon || !utilRemove)
        return false;

    const CBaseHandle worldWeaponHandle = hudWeapon->m_hOwnerEntity();
    if (!worldWeaponHandle.valid())
        return false;

    C_BaseEntity* resolvedWorldWeapon = I::GameEntity->Instance->Get<C_BaseEntity>(worldWeaponHandle.index());
    if (resolvedWorldWeapon != weapon)
        return false;

    auto* hud = reinterpret_cast<HudWeaponAddonLayout*>(hudWeapon);
    HudAddonDictionary& dictionary = hud->addons;
    const std::uint32_t addonIndex = findAddon(&dictionary, "keychain", KEYCHAIN_HASH, nullptr);

    if (addonIndex != INVALID_EHANDLE_INDEX)
    {
        if (addonIndex >= dictionary.Capacity() || !dictionary.entries)
            return false;

        CBaseHandle& addonHandle = dictionary.entries[addonIndex].entityHandle;
        if (addonHandle.valid())
        {
            if (C_BaseEntity* addon = I::GameEntity->Instance->Get<C_BaseEntity>(addonHandle.index()))
                utilRemove(addon);

            addonHandle = CBaseHandle{};
        }
    }

    hud->keychainState = 0xFFu;
    return true;
}

bool SkinApplication::NeedsUpdate(C_CSWeaponBase* weapon, C_EconItemView* item, const Config::item_skin_t& config, bool forceUpdate, ItemKind kind,
    bool ignoreStatTrakCount)
{
    if (!weapon || !item)
        return false;

    if (forceUpdate)
        return true;

    if (weapon->m_nFallbackPaintKit() != config.paintKit)
        return true;

    if (weapon->m_nFallbackSeed() != GetDesiredSeed(config))
        return true;

    if (weapon->m_flFallbackWear() != GetDesiredWear(config))
        return true;

    if (!ignoreStatTrakCount && weapon->m_nFallbackStatTrak() != GetDesiredStatTrak(config))
        return true;

    if (ignoreStatTrakCount && (weapon->m_nFallbackStatTrak() >= 0) != (GetDesiredStatTrak(config) >= 0))
        return true;   // StatTrak on / off still counts

    if (item->m_iEntityQuality() != GetDesiredQuality(config, kind))
        return true;

    char* customName = item->m_szCustomName();

    if (!customName)
        return !config.customName.empty();

    return std::strncmp(customName, config.customName.c_str(), 160) != 0;
}

bool SkinApplication::IsDefaultState(C_CSWeaponBase* weapon, C_EconItemView* item, ItemKind kind)
{
    if (!weapon || !item)
        return true;

    if (weapon->m_nFallbackPaintKit() != 0)
        return false;

    if (weapon->m_nFallbackStatTrak() != -1)
        return false;

    if (item->m_iEntityQuality() != GetBaseQuality(kind))
        return false;

    char* customName = item->m_szCustomName();

    return !customName || customName[0] == '\0';
}

void SkinApplication::Apply(C_CSWeaponBase* weapon, C_EconItemView* item, const Config::item_skin_t& config, C_CSPlayerPawn* localPawn, ItemKind kind)
{
    if (!weapon || !item || !localPawn)
        return;

    // the real gun's own stickers / charm / StatTrak / name (its networked attributes) don't show through ours
    if (kind == ItemKind::Weapon && EconItemAttributeManager::ReplaceRealItem())
        EconItemAttributeManager::ClearNetworkedAttributes(item);

    const bool finalStickerRemoved =
        kind == ItemKind::Weapon && UpdateStickerState(weapon, item, GetEffectiveStickerCount(config));

    const float wear = GetDesiredWear(config);
    const int seed = GetDesiredSeed(config);
    const int statTrak = GetDesiredStatTrak(config);

    EconItemAttributeManager::Remove(item);

    item->m_iItemIDHigh() = 0xFFFFFFFFu;
    item->m_bInitialized() = true;
    item->m_bDisallowSOC() = false;
    item->m_bRestoreCustomMaterialAfterPrecache() = true;
    item->m_iEntityQuality() = GetDesiredQuality(config, kind);

    weapon->m_nFallbackPaintKit() = config.paintKit;
    weapon->m_nFallbackSeed() = seed;
    weapon->m_flFallbackWear() = wear;
    weapon->m_nFallbackStatTrak() = statTrak;

    EconItemAttributeManager::StickerArray stickers{};
    EconItemAttributeManager::KeychainData keychain{};

    if (kind == ItemKind::Weapon)
    {
        for (std::size_t i = 0; i < stickers.size() && i < config.stickers.size(); ++i)
        {
            stickers[i].enabled = config.stickers[i].enabled;
            stickers[i].kit = config.stickers[i].kit;
            stickers[i].wear = config.stickers[i].wear;
            stickers[i].scale = config.stickers[i].scale;
            stickers[i].rotation = config.stickers[i].rotation;
            stickers[i].offsetX = config.stickers[i].offsetX;
            stickers[i].offsetY = config.stickers[i].offsetY;
            stickers[i].schema = config.stickers[i].schema;
        }

        keychain.enabled = config.keychain.enabled && config.keychain.id > 0;
        keychain.id = config.keychain.id;
        keychain.seed = config.keychain.seed;
        keychain.sticker = config.keychain.sticker;
        keychain.offsetX = config.keychain.offsetX;
        keychain.offsetY = config.keychain.offsetY;
        keychain.offsetZ = config.keychain.offsetZ;
    }

    EconItemAttributeManager::Create(
        item,
        config.paintKit,
        wear,
        seed,
        statTrak,
        0,
        kind == ItemKind::Weapon ? &stickers : nullptr,
        kind == ItemKind::Weapon ? &keychain : nullptr);

    // Keep the live keychain hidden from the normal HUD/material refresh; the
    // deferred keychain pass restores the ID and rebuilds the native world/HUD charm.
    if (kind == ItemKind::Weapon && keychain.enabled)
        EconItemAttributeManager::SetKeychainId(item, 0);

    SetCustomName(item, config.customName);
    item->m_name_description_ptr() = 0;

    const std::uint64_t meshMask = GetMeshMask(config.paintKit);

    if (kind == ItemKind::Knife)
    {
        ApplyKnifeMaterial(weapon, item, localPawn, meshMask);
        UpdateNametag(weapon, item);
        return;
    }

    ApplyWeaponMaterial(weapon, item, localPawn, meshMask, finalStickerRemoved, config.paintKit > 0);
    UpdateNametag(weapon, item);
}

void SkinApplication::ApplyDefault(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, ItemKind kind)
{
    if (!weapon || !item || !localPawn)
        return;

    const bool finalStickerRemoved =
        kind == ItemKind::Weapon && UpdateStickerState(weapon, item, 0);

    EconItemAttributeManager::Remove(item);

    item->m_iEntityQuality() = GetBaseQuality(kind);
    item->m_bInitialized() = true;
    item->m_bDisallowSOC() = false;
    item->m_bRestoreCustomMaterialAfterPrecache() = true;

    weapon->m_nFallbackPaintKit() = 0;
    weapon->m_nFallbackSeed() = 0;
    weapon->m_flFallbackWear() = 0.0f;
    weapon->m_nFallbackStatTrak() = -1;

    SetCustomName(item, {});
    item->m_name_description_ptr() = 0;

    if (kind == ItemKind::Knife)
    {
        SetMeshGroup(weapon, 1ULL);

        C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

        SetMeshGroup(hudWeapon, 1ULL);
        UpdateNametag(weapon, item);
        return;
    }

    C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

    if (finalStickerRemoved)
    {
        // No custom paint composite will replace the sticker material in the default
        // state, so use the native stamped release to reapply the base material now.
        ReleaseEntityCompositeMaterials(weapon, true);
        ReleaseEntityCompositeMaterials(hudWeapon, true);
    }

    weapon->PostDataUpdate(1);

    SetMeshGroup(weapon, 1ULL);
    SetMeshGroup(hudWeapon, 1ULL);
    UpdateNametag(weapon, item);
}

void SkinApplication::ClearHudWeaponIconFor(C_BaseEntity* weapon)
{
    if (!weapon || !I::GameEntity || !I::GameEntity->Instance)
        return;

    __try
    {
        const std::uintptr_t hud = FindHudElement("HudWeaponSelection");

        if (!hud)
            return;

        auto* selection = HudWeaponSelectionLayout::FromHudElement(hud);
        const HudWeaponSelectionEntry* data = selection->entries;
        const std::int32_t count = selection->count;

        if (!data || count <= 0 || count > 64)
            return;

        for (std::int32_t i = count - 1; i >= 0; --i)
        {
            const std::int32_t handle = data[i].weaponHandle;

            if (handle < 0)
                continue;

            C_BaseEntity* hudWeapon = I::GameEntity->Instance->Get<C_BaseEntity>(handle & ENT_ENTRY_MASK);

            if (hudWeapon == weapon)
            {
                ClearHudWeaponIconAtIndex(reinterpret_cast<std::uintptr_t>(selection), i, 0);
                return;
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

void SkinApplication::RegenerateSkins()
{
    using Fn = void(__fastcall*)();

    const Fn fn = M::ResolveCached([] { return reinterpret_cast<Fn>(M::scan("client.dll", Patterns::RegenerateSkins)); });

    if (fn)
        fn();
}


namespace
{
    // CS2's StatTrak counter / name tag: the class of their world entity and the hash of the HUD gun's addon name
    // ("stattrak" / "nametag": MurmurHash2 of the lowercase name, seed 0x31415926 - "keychain" = 0x0AA5272A, client.dll
    // uses all three)
    constexpr const char* MODULE_DESIGNERS[2] = { "stattrak_module", "nametag_module" };
    constexpr std::uint32_t MODULE_HASHES[2] = { 0xC8D7255Eu, 0xA6EBE9B9u };

    struct LookedModule
    {
        int index = 0;
        void* entity = nullptr;
        std::uint32_t original = 0xFFFFFFFFu;   // its m_clrRender before
        std::uint32_t painted = 0;
        bool done = false;                      // tinted (original kept)
        bool outlined = false;                  // CS2's outline on it
    };

    std::vector<LookedModule> g_looked[2];
    C_BaseEntity* g_lookWeapon[2]{};
    std::vector<LookedModule> g_lookWorld[2];   // the gun's world modules (a whole-list pass, once a second)
    std::vector<LookedModule> g_lookHudScan[2]; // ... and the ones hanging on the first-person gun (same pass)
    ULONGLONG g_lookScanAt[2]{};
    int g_lookHudLogged[2] = { -1, -1 };        // the last "first-person copy" state logged for this gun (-1 = none yet)

    // The HUD gun's addon whose name hashes to `hash` (MurmurHash2 of the lowercase name, seed 0x31415926), READ ONLY.
    // CS2's own find (Patterns::FindHudKeychainAddon) is built for 8-letter names - it hashes "keychain" / "stattrak"
    // with the length fixed at 8 - and ADDS the name when it doesn't find it: "nametag" (7 letters) never matched, and
    // every call added one more empty "nametag" entry. This walks the table itself: entry +0 = the hash's low 30 bits
    // (+ 2 flag bits, negative = empty slot), +4 = the whole hash, +0xC = the entity's handle; the slot count at +0x14.
    // Returns the entity's index, -1 = none. SEH only.
    int HudAddonIndex(HudWeaponAddonLayout* hud, std::uint32_t hash)
    {
        __try
        {
            const auto* table = reinterpret_cast<const std::uint8_t*>(&hud->addons);
            const HudAddonEntry* entries = hud->addons.entries;
            const std::uint32_t capacity = hud->addons.Capacity();
            std::uint32_t slots = *reinterpret_cast<const std::uint32_t*>(table + 0x14);

            if (!entries || capacity == 0 || slots == 0)
                return -1;

            slots = (std::min)((std::min)(slots, capacity), 4096u);

            for (std::uint32_t i = 0; i < slots; ++i)
            {
                const auto* raw = reinterpret_cast<const std::uint32_t*>(&entries[i]);

                if (static_cast<std::int32_t>(raw[0]) < 0 || ((raw[0] ^ hash) & 0x3FFFFFFFu) != 0 || raw[1] != hash)
                    continue;

                if (entries[i].entityHandle.valid())
                    return entries[i].entityHandle.index();
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }

        return -1;
    }

    // the module entities of `kind` on the gun (its world model's)
    int CollectWorldModules(C_BaseEntity* weapon, int kind, C_BaseEntity** out, int max)
    {
        if (!weapon || !I::GameEntity || !I::GameEntity->Instance)
            return 0;

        CGameSceneNode* weaponNode = weapon->m_pGameSceneNode();
        static std::vector<EntityScan::Found> found;   // game thread
        EntityScan::Collect(0, EntityScan::ALL_LAST, [](const char* designer)
        {
            return EntityScan::Named(designer, MODULE_DESIGNERS[0]) || EntityScan::Named(designer, MODULE_DESIGNERS[1]);
        }, found);

        int count = 0;

        for (const EntityScan::Found& entry : found)
        {
            if (count >= max)
                break;

            auto* entity = static_cast<C_BaseEntity*>(entry.entity);

            if (EntityScan::Named(entry.designer, MODULE_DESIGNERS[kind]) && entity != weapon && OnGun(entity, weapon, weaponNode))
                out[count++] = entity;
        }

        return count;
    }
}

namespace
{
    // An entity's place in the world (its scene node's m_vecAbsOrigin). SEH only.
    bool EntityOrigin(C_BaseEntity* entity, float* out)
    {
        const std::uint32_t offset = SchemaFinder::GetCached<hash_32_fnv1a_const("CGameSceneNode->m_vecAbsOrigin")>();

        if (!entity || !offset)
            return false;

        __try
        {
            CGameSceneNode* node = entity->m_pGameSceneNode();

            if (!node)
                return false;

            std::memcpy(out, reinterpret_cast<const std::uint8_t*>(node) + offset, 3 * sizeof(float));
            return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }
}

int SkinApplication::LookModules(int kind, C_BaseEntity* weapon, C_CSPlayerPawn* localPawn, bool tint, std::uint32_t rgb, std::uint32_t glowRgba,
    std::uint32_t* handles, int max, float* hudOrigin, bool* hudOk)
{
    kind = std::clamp(kind, 0, 1);

    if (hudOk)
        *hudOk = false;
    GlowOffsets at;
    at.glow = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BaseModelEntity->m_Glow")>();
    at.color = SchemaFinder::GetCached<hash_32_fnv1a_const("CGlowProperty->m_glowColorOverride")>();
    at.type = SchemaFinder::GetCached<hash_32_fnv1a_const("CGlowProperty->m_iGlowType")>();
    at.glowing = SchemaFinder::GetCached<hash_32_fnv1a_const("CGlowProperty->m_bGlowing")>();

    const auto typeChanged = M::ResolveCached([] { return reinterpret_cast<GlowTypeChangedFn>(M::scan("client.dll", Patterns::GlowTypeChanged)); });
    const auto colorChanged = M::ResolveCached([] { return reinterpret_cast<ColorChangedFn>(M::scan("client.dll", Patterns::ModelColorChanged)); });
    const std::uint32_t renderColour = SchemaFinder::GetCached<hash_32_fnv1a_const("C_BaseModelEntity->m_clrRender")>();
    const bool glowOk = at.glow && at.color && at.type && at.glowing && typeChanged;

    if (!I::GameEntity || !I::GameEntity->Instance)
        return 0;

    std::vector<LookedModule> now;
    bool hudFound = false;
    bool hudByAddon = false;
    const bool newWeapon = weapon && weapon != g_lookWeapon[kind];
    int worldCount = 0;

    if (weapon)
    {
        const ULONGLONG tick = GetTickCount64();
        C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

        if (weapon != g_lookWeapon[kind] || tick >= g_lookScanAt[kind])
        {
            if (weapon != g_lookWeapon[kind])
                g_lookHudLogged[kind] = -1;

            g_lookWeapon[kind] = weapon;
            g_lookScanAt[kind] = tick + 1000;
            g_lookWorld[kind].clear();
            g_lookHudScan[kind].clear();

            C_BaseEntity* found[8]{};
            const int count = CollectWorldModules(weapon, kind, found, 8);

            for (int i = 0; i < count; ++i)
                g_lookWorld[kind].push_back({ EntityIndex(found[i]), found[i] });

            // the first-person gun's own (in case its addon table doesn't name it)
            if (hudWeapon && hudWeapon != weapon)
            {
                const int onHud = CollectWorldModules(hudWeapon, kind, found, 8);

                for (int i = 0; i < onHud; ++i)
                    if (std::none_of(g_lookWorld[kind].begin(), g_lookWorld[kind].end(), [&](const LookedModule& m) { return m.entity == found[i]; }))
                        g_lookHudScan[kind].push_back({ EntityIndex(found[i]), found[i] });
            }
        }

        for (const LookedModule& module : g_lookWorld[kind])
            if (module.index >= 0 && I::GameEntity->Instance->Get<C_BaseEntity>(module.index) == module.entity)
                now.push_back(module);

        worldCount = static_cast<int>(now.size());

        // the first-person model's copy: its addon (read only - see HudAddonIndex), else the module hanging on that gun
        if (hudWeapon)
        {
            const int index = HudAddonIndex(reinterpret_cast<HudWeaponAddonLayout*>(hudWeapon), MODULE_HASHES[kind]);
            C_BaseEntity* addon = index >= 0 ? I::GameEntity->Instance->Get<C_BaseEntity>(index) : nullptr;

            if (addon && std::none_of(now.begin(), now.end(), [&](const LookedModule& m) { return m.entity == addon; }))
            {
                now.push_back({ index, addon });
                hudFound = hudByAddon = true;
            }

            for (const LookedModule& module : g_lookHudScan[kind])
                if (module.index >= 0 && I::GameEntity->Instance->Get<C_BaseEntity>(module.index) == module.entity
                    && std::none_of(now.begin(), now.end(), [&](const LookedModule& m) { return m.entity == module.entity; }))
                {
                    now.push_back(module);
                    hudFound = true;
                }

            // where the first-person copy is: its glow is drawn over it (CS2 draws no outline on the first-person gun)
            if (hudFound && hudOrigin && hudOk && static_cast<int>(now.size()) > worldCount)
                *hudOk = EntityOrigin(static_cast<C_BaseEntity*>(now[worldCount].entity), hudOrigin);
        }
    }

    // a new gun, or its first-person copy came / went: one log line - what was found (nothing: every entity on the gun
    // by class, to see what CS2 put there)
    if (weapon && (newWeapon || g_lookHudLogged[kind] != (hudFound ? 1 : 0)))
    {
        g_lookHudLogged[kind] = hudFound ? 1 : 0;
        char line[512];
        int written = snprintf(line, sizeof(line), "modules: the %s - %d on the gun in the world, first-person copy %s",
            kind == 0 ? "StatTrak counter" : "name tag", worldCount,
            hudFound ? (hudByAddon ? "found" : "found (on the gun, not in its addon table)") : "NOT found");

        if (now.empty())
        {
            static std::vector<EntityScan::Found> all;   // game thread
            EntityScan::Collect(0, EntityScan::ALL_LAST, nullptr, all);
            CGameSceneNode* weaponNode = weapon->m_pGameSceneNode();
            written += snprintf(line + written, sizeof(line) - written, "; on the gun:");

            for (const EntityScan::Found& entry : all)
            {
                auto* entity = static_cast<C_BaseEntity*>(entry.entity);

                if (entity != weapon && written < static_cast<int>(sizeof(line)) - 40 && OnGun(entity, weapon, weaponNode))
                    written += snprintf(line + written, sizeof(line) - written, " %s", entry.designer ? entry.designer : "?");
            }
        }

        Unboxer::LogLine(line);
    }

    // the ones that left (another gun, off): their own colour back, the outline off - if they're still that entity
    for (const LookedModule& old : g_looked[kind])
    {
        const bool still = std::any_of(now.begin(), now.end(), [&](const LookedModule& m) { return m.entity == old.entity; });

        if (still || I::GameEntity->Instance->Get<C_BaseEntity>(old.index) != old.entity)
            continue;

        if (old.done && colorChanged && renderColour)
            PaintModel(old.entity, renderColour, old.original & 0xFFFFFF, colorChanged, nullptr);

        if (old.outlined && glowOk)
            WriteGlow(old.entity, at, false, 0, true, typeChanged);
    }

    const bool outline = glowRgba != 0 && glowOk;

    for (LookedModule& module : now)
    {
        const auto before = std::find_if(g_looked[kind].begin(), g_looked[kind].end(), [&](const LookedModule& m) { return m.entity == module.entity; });

        if (before != g_looked[kind].end())
        {
            module.original = before->original;
            module.painted = before->painted;
            module.done = before->done;
            module.outlined = before->outlined;
        }

        if (colorChanged && renderColour)
        {
            if (tint && (!module.done || module.painted != rgb))
            {
                std::uint32_t previous = 0;

                if (PaintModel(module.entity, renderColour, rgb, colorChanged, module.done ? nullptr : &previous))
                {
                    if (!module.done)
                        module.original = previous;
                    module.painted = rgb;
                    module.done = true;
                }
            }
            else if (!tint && module.done)   // the colour switched off: its own back
            {
                PaintModel(module.entity, renderColour, module.original & 0xFFFFFF, colorChanged, nullptr);
                module.done = false;
            }
        }

        if (glowOk && (outline || module.outlined))
            WriteGlow(module.entity, at, outline, outline ? glowRgba : 0, outline != module.outlined, typeChanged);

        module.outlined = outline;
    }

    g_looked[kind].swap(now);

    int count = 0;

    for (const LookedModule& module : g_looked[kind])
    {
        if (count >= max || !handles)
            break;

        if (const std::uint32_t handle = HandleOf(module.entity); handle != 0xFFFFFFFFu && handle != 0)
            handles[count++] = handle;
    }

    return static_cast<int>(g_looked[kind].size());
}
