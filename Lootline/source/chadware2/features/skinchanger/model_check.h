#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// World -> Player model / Inventory -> a gun or knife -> Model: is a model file of yours safe to load? CS2 crashes on
// some (the 3D preview, the inspect, a match) - most of them made for an older CS2. Read straight from the file, never
// through the game's loader:
//  - Outdated: it still needs the old animation system CS2 removed (characters/models/shared/animgraphs/*.vanmgrph,
//    .../animsets/*.vmdl, any .vanmgrph) - the models made before CS2's AnimGraph 2;
//  - MissingParts: only its first-person arms model or some materials aren't there - it loads (CS2 puts its defaults
//    there), so it isn't blocked;
//  - Incomplete: another file it needs isn't there (its skeleton, animation graph, another model...);
//  - NotPlayer: (player models) no third-person character skeleton - first-person arms or a prop, not a body;
//  - NotWeapon: (gun / knife models) no weapon skeleton (animation/skeletons/weapons/...) - not a gun or knife model;
//  - Damaged: the file is cut off or isn't a model;
//  - Unreadable: it can't be opened.
// Results are kept per path (a file that changes is checked again). Any thread.
// "Load it anyway" lets one through for this session: Usable() is what the 3D preview, the inventory and the skin
// changer go by.
namespace ModelCheck
{
    enum class Verdict : int { Ok = 0, MissingParts, Outdated, Incomplete, NotPlayer, Damaged, NotWeapon, Unreadable };
    enum class Target : int { Player = 0, Weapon = 1 };

    struct Result
    {
        Verdict verdict = Verdict::Unreadable;
        std::string detail;     // English: what's wrong ("needs characters/models/shared/animgraphs/player_t.vanmgrph"), "" = fine
        int missing = 0;        // files it needs that aren't there
        std::string skeleton;   // gun / knife models: the weapon skeleton it's made for ("knife_karambit", "ak47"), "" = none
    };

    // `model`: "characters/models/x/y.vmdl" / "weapons/models/x/y.vmdl" (what SetModel takes), a file in the game folder
    [[nodiscard]] Result Check(const std::string& model, Target target = Target::Player);

    // A model that isn't a file in the game folder (one in a Workshop download's .vpk): `read` reads its compiled file
    // (offset, out, size), `alsoHas` says whether a file it needs ("x.vmat_c", lowercase) is next to it (in that .vpk).
    using ReadFn = std::function<bool(std::uint64_t offset, void* out, std::uint32_t size)>;
    using HasFn = std::function<bool(const std::string& compiledName)>;
    [[nodiscard]] Result CheckData(std::uint64_t size, const ReadFn& read, const HasFn& alsoHas, Target target);

    // The files a compiled resource needs (its RERL block: "materials/x.vmat"...). False: not a CS2 resource / cut off.
    bool References(std::uint64_t size, const ReadFn& read, std::vector<std::string>& out);

    // it loads (Ok, MissingParts); the others can crash CS2 or aren't the right kind of model
    [[nodiscard]] inline bool Loads(Verdict verdict) { return verdict == Verdict::Ok || verdict == Verdict::MissingParts; }
    [[nodiscard]] inline bool Safe(const std::string& model, Target target = Target::Player) { return Loads(Check(model, target).verdict); }

    // "Load it anyway (it may crash CS2)": this model is used even so, until CS2 closes
    void Allow(const std::string& model);
    [[nodiscard]] bool Allowed(const std::string& model);
    // "Model is OK": the ones you marked (kept in the settings - the menu hands the list over), shown purple as
    // "approved" and used like a fine one
    void SetApproved(const std::vector<std::string>& models);
    [[nodiscard]] bool Approved(const std::string& model);
    // Safe, approved or allowed: what the preview / the inventory / the skin changer use
    [[nodiscard]] inline bool Usable(const std::string& model, Target target = Target::Player)
    {
        return model.empty() || Safe(model, target) || Approved(model) || Allowed(model);
    }

    // a short tag for lists ("outdated", "incomplete"...), "" for Ok; a title and a sentence for the 3D view (English:
    // tr() them)
    [[nodiscard]] const char* Tag(Verdict verdict);
    [[nodiscard]] const char* Title(Verdict verdict);
    [[nodiscard]] const char* Explain(Verdict verdict);

    // <game>\csgo (from client.dll's place), "" = not found
    [[nodiscard]] std::wstring CsgoFolder();
    // a file CS2 can load for `reference` ("x.vmat" -> "x.vmat_c": the game's packs or a loose file)
    [[nodiscard]] bool GameHas(const std::string& reference);
}
