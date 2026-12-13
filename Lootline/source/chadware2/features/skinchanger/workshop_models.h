#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "model_check.h"

// Models from your Steam Workshop downloads: any CS2 Workshop item you're subscribed to (a model pack, a map with its
// own characters...) is a .vpk in <steamapps>\workshop\content\730\<item id>\. Lootline reads those .vpk files itself
// and lists the player models (characters/models/...) and gun / knife models (weapons/models/...) in them; Copy puts
// one model - and every file it needs that CS2 doesn't have - into the game folder (csgo\...), where the World tab and
// the Inventory find it like a model you put there yourself. Only the files that model needs, nothing of the game's
// own is replaced. Read only from Steam's folder, nothing is downloaded. Render thread.
namespace WorkshopModels
{
    struct Model
    {
        std::string path;    // "characters/models/x/y.vmdl" (what SetModel takes)
        std::string name;    // "y"
        std::string folder;  // "x"
        std::string item;    // the Workshop item's id
        std::string title;   // ... and its title (publish_data.txt), "" = none
        ModelCheck::Target target = ModelCheck::Target::Player;
        int vpk = -1;        // which .vpk it's in (inside)
    };

    // The models found so far: the Workshop folder is read a little each frame after Rescan (Tick); Scanning() = not done.
    [[nodiscard]] const std::vector<Model>& List();
    void Rescan();
    [[nodiscard]] bool Scanning();
    [[nodiscard]] int Downloads();          // Workshop items with a .vpk
    [[nodiscard]] std::wstring Folder();    // <steamapps>\workshop\content\730, "" = not found

    // already a file in the game folder (copied, or put there by hand)
    [[nodiscard]] bool InGameFolder(const std::string& path);
    // the check of a model inside its .vpk: what it needs is looked for in the game and in that .vpk (cached)
    [[nodiscard]] ModelCheck::Result Check(const Model& model);

    // Copy `model` into the game folder: a job done a bit each frame (Tick). False: another one is going / it isn't there.
    bool StartCopy(const Model& model);
    struct Progress
    {
        bool busy = false;
        bool done = false;          // the last one finished (ok or not)
        bool ok = false;
        std::string path;           // its model
        int files = 0;              // files copied
        int skipped = 0;            // ... the game already had
        int missing = 0;            // ... it needs that aren't anywhere
        std::uint64_t bytes = 0;
        std::string error;          // English, "" = fine
    };
    [[nodiscard]] Progress GetProgress();

    // every frame (any tab): the scan and the copy go on
    void Tick();

    // The models that are files in the game folder (csgo\characters\models / csgo\weapons\models: yours - the game's
    // own are packed, not files), "x/y.vmdl" paths, sorted. Read once (rescan = again).
    [[nodiscard]] const std::vector<std::string>& GameFolderModels(ModelCheck::Target target, bool rescan = false);
}
