#pragma once

#include <cstdint>

// Lootline's own materials on your things, only on your screen:
//  - neon charms: the charm on the gun in your hands glows like a neon tube (the game's bloom included);
//  - weapon materials (Inventory -> a gun / knife -> Material): the gun in your hands in neon, gold, chrome or a colour.
//
// How: scenesystem's model draw (CAnimatableSceneObjectDesc's "draw array", hooked in hooks.cpp) gets a list of mesh
// records. The records whose scene object belongs to one of the lit entities get that group's material for that one
// draw (put back right after). Colours come from the entities' own render colour (m_clrRender, set by SkinApplication) -
// the materials take the model's tint.
namespace Neon
{
    // the weapon materials (Unboxer::Finish::style)
    enum : int
    {
        STYLE_NONE = 0,
        STYLE_NEON = 1,
        STYLE_GOLD = 2,
        STYLE_CHROME = 3,
        STYLE_SOLID = 4,
        STYLE_FROST = 5,        // ice: CS2's frost crystals (materials/dev/frost.vtex, the Cobblestone update)
        STYLE_COUNT = 6,
    };

    // World -> Hands: a part's look (Config::menu.gloveLook / sleeveLook)
    inline constexpr int HAND_LOOK_FROST = 3;

    // Game thread, every frame: the charms to light (their entity handles), count 0 = none, in `style`'s material
    // (Inventory -> a gun -> Charm colour & glow; the World tab's: neon). Makes the material the first time it's needed
    // (the game's material system is up by then) and writes the log lines.
    void SetCharms(const std::uint32_t* handles, int count, int style = STYLE_NEON);
    // Game thread, every frame: the gun in your hands (its world + first-person model handles) and its material style.
    void SetWeapon(const std::uint32_t* handles, int count, int style);
    // Game thread, every frame: Neon on a knife's blade only - a material of the knife's own textures (`knifeModel`'s:
    // its look stays) whose glow is masked by its colour texture: the bright steel glows in `rgb` (bytes R, G, B), the
    // darker handle hardly. False: that material couldn't be made (the caller lights the whole knife instead).
    bool SetKnifeBlade(const std::uint32_t* handles, int count, const char* knifeModel, std::uint32_t rgb);
    // Game thread, every frame: Inventory -> StatTrak & name tag's colour - every draw of these entities (`group` 0 the
    // StatTrak counter, 1 the name tag) gets `rgb` (bytes R, G, B) as its draw colour, the material left as it is (the
    // digits / the name stay). count 0 = none. Their own colour updates miss some of their meshes (the user: "the numbers
    // only sometimes change, in rainbow"); this is every frame, every mesh.
    void SetTints(int group, const std::uint32_t* handles, int count, std::uint32_t rgb);
    // Game thread, every frame: Inventory -> StatTrak & name tag -> Glow: the StatTrak counter's BODY in the neon
    // material, in `rgb` (bytes R, G, B) - like the neon charms. Its digits are their own material
    // (stattrak_module_display) and stay as they are. count 0 = off. false: it can't be lit (no draw hook / no material).
    bool SetStatTrakGlow(const std::uint32_t* handles, int count, std::uint32_t rgb);
    // ... the name tag: the whole tag in neon (one mesh, one material - its letters are printed into that material, so
    // they don't show while it glows). Same rules.
    bool SetNameTagGlow(const std::uint32_t* handles, int count, std::uint32_t rgb);

    // Game thread, every frame: World -> Hands - your first-person arms' draws (their entity handles) by part: gloves[i]
    // = that part is a glove model, else the arms / sleeves (a skinned glove's material is a generated one, its name says
    // nothing). Each part: look 0 its own, 1 in its colour (PaintHands tints the model; its skin - bare_arm*.vmat, in
    // every glove model - gets a copy of its material that ignores the tint), 2 neon in `rgb` (bytes R, G, B; the colour
    // in the material, so the model isn't tinted and the skin stays). count 0 = none.
    void SetHands(const std::uint32_t* handles, const bool* gloves, int count, int gloveLook, std::uint32_t gloveRgb, int sleeveLook,
        std::uint32_t sleeveRgb);

    // Game thread, every frame: entities always drawn in first person (your arms and their parts, the gun in your hands
    // and its first-person copy) - where a scene object keeps its owner is found with them (see neon.cpp).
    void SetProbeHandles(const std::uint32_t* handles, int count);
    [[nodiscard]] bool OwnerKnown();

    // hooks.cpp: the draw hook went in (or not) / is being taken out
    void SetHookActive(bool on);
    void Stop();

    // the draw hook went in and the neon material was made: the whole charm glows (else only the tint + CS2's outline)
    [[nodiscard]] bool Ready();
    [[nodiscard]] bool HookActive();

    // Inside the draw hook, around the game's draw: swaps the material of the lit meshes, puts it back when it ends.
    class Swap
    {
    public:
        Swap(void* records, int count) noexcept;
        ~Swap();
        Swap(const Swap&) = delete;
        Swap& operator=(const Swap&) = delete;

    private:
        static constexpr int MAX = 48;
        std::uint8_t* records_ = nullptr;
        int saved_ = 0;
        int index_[MAX]{};
        void* material_[MAX]{};
        int tinted_ = 0;
        int tintIndex_[MAX]{};
        std::uint32_t tintColour_[MAX]{};
    };
}
