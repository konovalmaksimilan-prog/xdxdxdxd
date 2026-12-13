#pragma once

#include <cstdint>
#include <string>
#include <vector>

class C_BaseEntity;

namespace SkinChanger
{
    // Game thread: the model an entity shows now ("weapons/models/.../x.vmdl"), null = none / can't tell.
    [[nodiscard]] const char* ModelNameOf(C_BaseEntity* entity);
    // Game thread: an entity's model to `model` (loaded first, like the agents'). False = the function isn't found.
    bool SetEntityModel(C_BaseEntity* entity, const char* model);
    // Game thread: a player's body to an agent model, the agent changer's way (its collision box kept). True = it shows
    // that model now (false: not loaded / came out as the ERROR model).
    bool SetPlayerModel(C_BaseEntity* pawn, const char* model);
    // Game thread: a demo is playing (no model swaps then: CS2's animation crashes on them)
    [[nodiscard]] bool PlayingDemo();

    void Run();
    // The knife the changer puts in your hand on the side you're playing (0 = none / off). Any thread.
    [[nodiscard]] std::uint16_t LiveKnifeDefinition();
    void RunAgentChanger();
    void ForceUpdate();
    void ForceAgentUpdate();

    // Another player model for one frame, then yours again. On a model change the game rebuilds your first-person
    // gloves and the glove changer puts yours back on: this is what brings them back after selling a defuse kit
    // (GloveChanger does it by itself then; the Misc tab has a button too). Any thread; done in RunAgentChanger.
    void RefreshPlayerModel();
    // Game thread: a resource loaded by name ("particles/....vpcf", "characters/models/....vmdl") through the resource
    // system's precache (the agent models' way). False = the functions aren't found.
    bool PrecacheResource(const std::string& path);
    // World tab -> Player model (render thread, every frame): a model of your own ("characters/models/x/y.vmdl", a file
    // in the game folder) instead of the agent; "" = the agent / your own. A model that comes out as the ERROR model is
    // put back and left alone (CustomPlayerModelFailed).
    void SetCustomPlayerModel(const std::string& path);
    [[nodiscard]] bool CustomPlayerModelFailed(const std::string& path);
    bool IsAgentDefinitionRejected(std::uint16_t definitionIndex);
    void PrecacheAgentModels();
    void Reset();

    // Hold live application until the current continuous UI edit is committed.
    void SetInteractiveEditActive(bool active);
    [[nodiscard]] bool IsInteractiveEditActive();
    [[nodiscard]] bool IsUpdatePending();
    void ProcessPendingKeychains();

    // Game thread, every FRAME_NET_UPDATE_END (pawn may be null): records what the menu may ask about the local
    // player — alive or not, which guns it holds — so the render thread never walks game entities itself.
    void UpdateLiveInfo(void* localPawn);

    // Guns you're holding right now (active one first), as recorded by UpdateLiveInfo. Any thread.
    [[nodiscard]] std::vector<std::uint16_t> GetOwnedWeaponDefinitionIndices();

    // Optional: where charm reports go (one line each: what charms hang on a gun when it's first seen, after ours goes
    // on, 3 s later, and when one has to be put back). Set once at startup; null (the default) = no reports.
    void SetCharmLog(void (*log)(const char* line));

    // Optional (Lootline): is this item id one of your own inventory items? A server running in your own game (you host,
    // offline practice) hands your guns and gloves those very items - with their paint, stickers and charm - and keeps
    // sending them again. The skin changer lets the game draw such a gun and only fits its model to the paint (fighting
    // it cleared the paint the game was about to show and gave up unpainted after 5 tries); the glove changer leaves
    // such gloves alone. Set once at startup; null (the default) = every gun is the skin changer's.
    void SetOwnItemCheck(bool (*isOwnItem)(std::uint64_t id));
    // The item view (a C_EconItemView) carries one of those items. False without SetOwnItemCheck. Game thread.
    [[nodiscard]] bool IsOwnInventoryItem(const void* itemView);
    // A line in Lootline's log (SetCharmLog's; nothing without one). Any thread.
    void Report(const char* line);
}
