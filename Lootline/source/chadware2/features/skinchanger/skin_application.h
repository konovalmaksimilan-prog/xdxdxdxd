#pragma once

#include <cstdint>
#include <string>

class C_BaseEntity;
class C_CSWeaponBase;
class C_CSPlayerPawn;
class C_EconItemView;

namespace Config
{
    struct item_skin_t;
}

namespace SkinApplication
{
    enum class ItemKind
    {
        Weapon,
        Knife
    };

    bool NeedsUpdate(C_CSWeaponBase* weapon, C_EconItemView* item, const Config::item_skin_t& config, bool forceUpdate, ItemKind kind,
        bool ignoreStatTrakCount = false);
    bool IsDefaultState(C_CSWeaponBase* weapon, C_EconItemView* item, ItemKind kind);

    void Apply(C_CSWeaponBase* weapon, C_EconItemView* item, const Config::item_skin_t& config, C_CSPlayerPawn* localPawn, ItemKind kind);
    void ApplyDefault(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, ItemKind kind);

    bool RebuildHudKeychainAddon(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn);

    // Charms hanging on a gun's world model (C_KeychainModule entities, "keychain_module", parented to the gun or owned
    // by it). Game thread. RemoveWorldKeychains takes every one of them off right away (the game's own removal, the
    // one AddKeyChainEntity uses) and says how many there were. WorldKeychains counts them; firstDefinition = the
    // first one's charm id (0 = unknown).
    int RemoveWorldKeychains(C_BaseEntity* weapon);
    int WorldKeychains(C_BaseEntity* weapon, int& firstDefinition);
    // For a charm report: every charm entity on the gun, the first-person model's charm copy. Game thread.
    std::string DescribeKeychains(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn);

    // World tab -> Glowing charms / Inventory -> Charm colour & glow: the charms on `weapon` (its world charms and the
    // first-person model's copy) get `rgba`'s colour (bytes R, G, B; A darkens it) as their render colour and, with
    // `outline`, CS2's glow outline (C_BaseModelEntity::m_Glow) in it. The ones lit before that aren't on this gun any
    // more get their own colour back; weapon null / on false: all of them. Game thread, every frame.
    void GlowCharms(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn, bool on, std::uint32_t rgba, bool outline = true);
    // Where the first-person charm GlowCharms last found is (world units; CS2 puts the HUD model in the world at your
    // eyes). False: none (no charm, not in first person). Game thread.
    bool HudCharmOrigin(float out[3]);
    // The entity handles of the charms GlowCharms lit last (world + first person) - for Neon (game thread). Returns the count.
    int LitCharmHandles(std::uint32_t* out, int max);
    // Inventory -> Material: the gun in your hands - its world model and its first-person model - gets `rgb` (bytes R, G,
    // B) as its render colour; weapon null: their own colour back. Fills their handles for Neon, returns the count.
    // Game thread.
    int FinishWeapon(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn, std::uint32_t rgb, std::uint32_t* handles, int max);
    // Inventory -> StatTrak & name tag: the StatTrak counter (kind 0) / the name tag (kind 1) on `weapon` - its world model
    // (a "stattrak_module" / "nametag_module" entity on the gun) and the first-person copy (the HUD gun's "stattrak" /
    // "nametag" addon) - tinted `rgb` (bytes R, G, B) when `tint`, with CS2's glow outline in `glowRgba` (bytes R, G, B, A;
    // 0 = none). weapon null: all back as they were. Game thread, every frame.
    // Returns how many it found; handles (up to max): theirs, for Neon::SetTints. hudOrigin (3 floats, may be null): where
    // the first-person copy is (world), *hudOk = it was found (CS2's outline isn't drawn on it: CombatFx draws its glow).
    int LookModules(int kind, C_BaseEntity* weapon, C_CSPlayerPawn* localPawn, bool tint, std::uint32_t rgb, std::uint32_t glowRgba,
        std::uint32_t* handles = nullptr, int max = 0, float* hudOrigin = nullptr, bool* hudOk = nullptr);

    // The gun's first-person model (cs2_hudmodel_weapon) gets its AG2 animation graph rebuilt: after a knife change it
    // keeps the old knife's graph (inspect / reload restart and stutter). Game thread. "" = done, else why not.
    const char* RebuildHudAnimGraph(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn);

    // The gun's first-person model (cs2_hudmodel_weapon under the pawn's first-person arms), null if it has none (a
    // holstered gun). Game thread.
    C_BaseEntity* HudWeaponOf(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn);
    // Your first-person arms (cs2_hudmodel_arms) and the parts hanging on them - not the first-person gun: their entity
    // handles, for Neon::SetHands. Game thread. Returns the count.
    // gloves (optional): for each handle, whether that part is a glove model (its model name has "glove")
    int HudArmsHandles(C_CSPlayerPawn* localPawn, std::uint32_t* out, int max, bool* gloves = nullptr);
    // World -> Hands: your first-person arms' parts in a colour - their render colour (m_clrRender: an animated model's
    // draws take their tint from it, not from the draw). A part whose model is a glove model gets `gloveRgb`, the arms
    // (the agent's sleeves) `sleeveRgb` (bytes R, G, B); paint false = its own colour back. localPawn null: all back.
    // Game thread, every frame.
    void PaintHands(C_CSPlayerPawn* localPawn, bool paintGloves, std::uint32_t gloveRgb, bool paintSleeves, std::uint32_t sleeveRgb);
    // an entity's handle (index | serial << 15), 0xFFFFFFFF = unreadable
    [[nodiscard]] std::uint32_t HandleOfEntity(C_BaseEntity* entity);

    // A gun the game draws from one of your own inventory items (SkinChanger's own-item case): only its model is fitted
    // to the paint - an old CS:GO paint (use_legacy_model) needs the gun's old mesh, and nothing else puts it on there
    // (on the CS2 mesh the paint lands on the wrong UVs: scrambled, or none to see). World and first-person model; only
    // the mesh (the game's skin material stays). Cheap when nothing's off. True = something changed. Game thread.
    bool FitModelToPaint(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, int paintKit);

    void ClearHudWeaponIconFor(C_BaseEntity* weapon);
    void RegenerateSkins();
}
