#pragma once

#include "../../config/config.h"

// The Profile tab: what CS2 shows as YOUR ranks, level, commendations and medals - only on this PC, nothing is sent
// anywhere.
//  - the main menu (your player card, the player over your agent): panorama's MyPersonaAPI / FriendsListAPI answer with
//    these (hooks.cpp asks the functions below; false = the game's own number)
//  - a match: your own line on the scoreboard reads your controller's fields - written every tick (GameTick)
namespace Profile
{
    // Render thread, every frame: the settings the hooks and the main thread use (copied when they changed).
    void Publish(const Config::profile_t& settings);

    // Main thread (the panorama hooks). type: "Competitive" / "Wingman" / "Premier" (MyPersonaAPI.GetPipRankCount: a
    // rank 0 - 18, Premier's rating).
    bool Rank(const char* type, int& out);
    bool Wins(const char* type, int& out);
    // PartyListAPI (the small card by your agent while a lobby is up): for you, the rank type to show - the lobby's own
    // (gameType) when you set that one, else your first one switched on (Premier, Competitive, Wingman). Null: not you /
    // nothing set (the game's).
    const char* ShownRankType(const char* xuid, const char* gameType);
    // FriendsListAPI for a player (xuid as text): only yours is changed.
    bool Level(const char* xuid, int& out);
    bool Xp(const char* xuid, int& out);
    bool Commends(const char* xuid, const char* key, int& out);   // "friendly" / "teaching" / "leader"
    bool XpTrail(const char* xuid, int& out);
    bool MedalCount(const char* xuid, int& out);
    bool MedalAt(const char* xuid, int index, int& out);
    bool MedalFeatured(const char* xuid, int& out);

    // Main thread, every panorama frame: a match's scoreboard (your controller's rank / level / commends) and, after a
    // change, the main menu told to redraw your card.
    void GameTick();
}
