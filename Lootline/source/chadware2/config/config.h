#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace Config
{
    struct ui_t
    {
        std::string themePreset = "__DEFAULT__";
    };

    inline ui_t ui{};

    // Inventory -> Custom colour -> the colour library: a saved palette (its mode and three colours as the game's Color:
    // 0xAABBGGRR)
    struct palette_t
    {
        int mode = 4;
        std::uint32_t a = 0;
        std::uint32_t b = 0;
        std::uint32_t c = 0;
    };

    // A skin you picked recently (Guns page → "Recent"). Only the last six are kept.
    struct recent_skin_t
    {
        std::uint16_t definitionIndex = 0;
        int paintKit = 0;
    };

    // Menu / interface settings. Global (not per skin-config): auto-loaded on inject and auto-saved when changed,
    // to %USERPROFILE%\.standalone_skinchanger\menu.json (see ConfigManager::LoadMenuSettings / SaveMenuSettings).
    // The Profile tab: what CS2 shows as YOUR ranks, level, commendations and medals - only on this PC (your player card,
    // the player over your agent, your own line on a match's scoreboard). Nothing is sent anywhere. Each part its own
    // switch, all under `enabled`.
    struct profile_t
    {
        bool enabled = false;
        bool competitive = true;
        int  competitiveRank = 18;   // 0 unranked, 1 Silver I ... 18 The Global Elite
        int  competitiveWins = 250;
        bool wingman = true;
        int  wingmanRank = 18;
        int  wingmanWins = 250;
        bool premier = true;
        int  premierRating = 30000;  // CS2's number ("30,000"), its colour from the number
        int  premierWins = 250;
        bool level = true;
        int  xpLevel = 40;           // 1 - 40
        int  xp = 0;                 // into that level, 0 - 4999
        bool commends = false;
        int  friendly = 0;
        int  teacher = 0;
        int  leader = 0;
        bool weekStreak = false;
        int  xpTrail = 0;            // the weekly XP streak ("XP trail") level
        bool medals = false;
        std::vector<int> medalList;  // coin / medal / pin item definitions, the first one featured

        bool operator==(const profile_t&) const = default;
    };

    // Themes tab: the menu's look. Each theme keeps its own settings (2026-11-05, the user: "for each theme, their settings,
    // not global settings for all"): 0 Lootline, 1 Aurora, 2 Windows XP, 3 CS 1.6 (old Steam), 4 Frosted glass.
    inline constexpr int THEME_COUNT = 5;

    struct theme_t
    {
        int   tabs = 0;                  // where the tabs are: 0 on top, 1 a side bar on the left, 2 on the right
        bool  iconsOnly = false;         // the side bar shows just the tabs' icons (a slim bar)
        int   main = 0x0D0E12;           // the window's colour, 0xRRGGBB
        int   accent = 0xECB43C;         // the accent: the selected tab, buttons, switches, sliders
        bool  accentRgb = false;         // ... cycling through the colours instead
        int   opacity = 100;             // how solid the window is, 40 - 100 %
        bool  blur = false;              // the game behind the menu blurred (frosted glass)
        int   blurStrength = 2;          // 1 - 4
        bool  stars = false;             // stars drifting behind the pages
        int   starDensity = 100;         // how many, 0 - 100 %
        float starSpeed = 0.55f;         // how fast they drift, 0.05 - 5 x
        bool  rays = false;              // god rays fanning down from the top bar
        bool  lights = false;            // northern lights waving behind the pages
        bool  tabSweep = false;          // a light sweep over the tab you point at
        bool  cardSheen = false;         // ... over the card you point at
        bool  reducedMotion = false;     // nothing moves: no sweeps, the stars / rays / lights stand still
        // the background's details (Themes -> Background details)
        float starSize = 1.0f;           // 0.4 - 2.5
        float starTwinkle = 1.0f;        // 0 - 2
        float starWhite = 0.0f;          // 0 = the accent, 1 = white
        bool  shootingStars = true;
        float shootingRate = 1.0f;       // about one every 6 s at 1
        int   rayCount = 5;              // 1 - 9
        float rayStrength = 1.0f;        // 0.2 - 3
        float raySpeed = 1.0f;           // 0 - 3
        float rayWidth = 1.0f;           // 0.4 - 2.5
        int   raySource = 1;             // 0 top left, 1 top middle, 2 top right
        bool  rayGlow = true;            // a soft glow where the rays start
        bool  rayDust = true;            // dust drifting in the rays
        float lightsStrength = 1.0f;     // 0.2 - 3
        float lightsSpeed = 1.0f;        // 0 - 3
    };

    // a theme's own starting settings (and its "back to the theme's look")
    inline theme_t DefaultTheme(int index)
    {
        theme_t t;

        switch (index)
        {
        case 1:   // Aurora: see-through indigo glass, the tabs down the left
            t.tabs = 1; t.main = 0x252A4B; t.accent = 0xB9B2FF; t.opacity = 90; t.tabSweep = true; t.cardSheen = true;
            break;
        case 2:   // Windows XP (Luna): the beige window, the blue title bar
            t.main = 0xECE9D8; t.accent = 0x316AC5;
            break;
        case 3:   // CS 1.6 / old Steam: olive, bevelled, Tahoma
            t.main = 0x4C5844; t.accent = 0xC4B550;
            break;
        case 4:   // Frosted glass: the game blurred behind see-through panels
            t.main = 0x161B28; t.accent = 0xEAF2FF; t.opacity = 50; t.blur = true; t.blurStrength = 3; t.tabSweep = true; t.cardSheen = true;
            break;
        default:  // Lootline
            break;
        }

        return t;
    }

    struct menu_t
    {
        int   language = 0;          // 0 = English, 1 = Russian
        int   scaleMode = 0;         // 0 = Auto (from the game resolution), 1 = Manual
        float uiScale = 1.0f;        // multiplier on top of Auto (or the whole scale in Manual)
        float fontScale = 1.0f;      // text size on top of the UI scale
        float width = 1240.0f;       // menu size before UI scale
        float height = 800.0f;
        bool  animations = true;     // fade in when the menu opens
        float animSpeed = 0.20f;     // fade duration in seconds
        int   menuKey = 0x24;        // VK_HOME (Chadware uses Insert)
        int   stretchMode = 0;       // 0 = Normal look, 1 = Crisp (match game stretch), 2 = Off (original)
        bool  autoLoadConfig = true; // load the last used config when you inject
        bool  notifications = true;  // small pop-ups at the side of the screen ("AK-47 | Redline applied")
        int   skinSort = 1;          // skin grids: 0 = A-Z, 1 = rarity (best first), 2 = popular (the most wanted first)

        // Randomizer (Skins tab): what "Randomize" rolls, and whether it re-rolls on every respawn.
        bool  randomGuns = true;
        bool  randomStickers = true;
        bool  randomCharms = false;
        bool  randomKnife = true;
        bool  randomGloves = true;
        bool  randomAgent = false;
        bool  randomMusicKit = false;
        bool  randomEveryRound = false;

        // Viewmodel (how your gun sits on screen). Written into the game's viewmodel settings after its own
        // 60-68 FOV clamp, so any FOV works.
        bool  viewmodelEnabled = false;
        float viewmodelFov = 68.0f;
        float viewmodelX = 2.5f;
        float viewmodelY = 0.0f;
        float viewmodelZ = -1.5f;
        // Misc -> View: the picture stretched to this aspect ratio (r_aspectratio; 0 = the game's), on its switch
        bool  aspectRatioOn = false;
        float aspectRatio = 1.3333f;
        // World tab (features/world): CS2's own particle effects around you - World::WEATHER_NAMES
        bool  weatherOn = false;
        int   weatherType = 0;
        int   weatherDensity = 2;    // the grid's reach: 1 - 3 cells each way
        int   weatherAmount = 2;     // copies of the effect per cell: 1 - 6 (each kind has its own cap)
        // World tab -> Colours: the map's sky tint (0xRRGGBB) and brightness, and the exposure (night mode < 1 < bright)
        bool  skyColourOn = false;
        int   skyColour = 0x6A5ACD;
        float skyBrightness = 1.0f;
        bool  skyLightingToo = false;   // the map's light takes the sky colour too (env_sky's lighting-only tint)
        bool  brightnessOn = false;
        float brightness = 1.0f;
        // World tab -> Sky & fog: another map's sky (World::SKY_NAMES), the map's fog thicker / closer / in a colour
        bool  skyBoxOn = false;
        int   skyBox = 0;
        bool  fogOn = false;
        int   fogThickness = 60;     // 0 - 100 %
        int   fogDistance = 50;      // 0 far - 100 close
        bool  fogColourOn = false;
        int   fogColour = 0xFF8C3A;  // 0xRRGGBB (a gradient fog's colour)
        // World tab -> Bullet tracers (features/world/combat_fx): your bullets as glowing beams
        bool  tracersOn = false;
        int   tracerColour = 0x00E5FF;
        bool  tracerRainbow = false;
        float tracerWidth = 2.0f;        // px, 1 - 8
        float tracerSeconds = 1.0f;      // 0.2 - 5
        bool  tracerGlow = true;
        bool  tracerImpacts = true;      // a glowing dot where it hit
        bool  tracerFromGun = true;      // from the gun (else from your eyes)
        // ... Damage numbers: your hits' damage floating up where your bullet landed
        bool  damageNumbersOn = false;
        int   damageColour = 0xFFFFFF;
        float damageSize = 1.0f;         // 0.6 - 2.5
        bool  damageHeadshotGold = true;
        // ... Celebrations: fireworks / balloons around you (CombatFx::CELEBRATE_NAMES)
        bool  celebrateRoundWin = false;
        bool  celebrateMvp = false;
        int   celebrateEffect = 0;           // CombatFx::ROUND_EFFECT_NAMES
        bool  celebrateRoundLoss = false;    // ... when your team loses a round
        int   celebrateLoseEffect = 2;
        // ... Ragdolls (CombatFx::RAGDOLL_NAMES): Custom's gravity / push (x the game's own)
        bool  ragdollOn = false;
        int   ragdollMode = 0;
        float ragdollGravity = 1.0f;     // -2 - 5
        float ragdollPush = 1.0f;        // 0 - 20
        // World tab -> Player model: a model file of your own (characters/models/...vmdl in the game folder)
        bool  playerModelOn = false;
        std::string playerModel;
        // the 3D previews (Inventory, Add items, World -> Player model): turn by themselves; the picture a custom model
        // agent gets (World -> Player model -> Add to inventory): on a colour (0xRRGGBB) instead of see-through
        bool  previewSpin = false;
        bool  preview3d = true;                    // the 3D previews (World -> Player model, Inventory) on
        std::vector<std::string> approvedModels;   // models you marked "Model is OK" (purple, "approved"; ModelCheck)
        // World tab -> Hands: your first-person gloves / sleeves - 0 their own, 1 a colour, 2 neon (glowing in the colour)
        int   gloveLook = 0;
        int   gloveColour = 0x00E5FF;
        bool  gloveRainbow = false;
        int   sleeveLook = 0;
        int   sleeveColour = 0xFF2BD6;
        bool  sleeveRainbow = false;
        bool  pictureBackgroundOn = false;
        int   pictureBackground = 0x1B2030;
        // World tab -> Hit & kill (features/effects): Effects::SOUND_NAMES / EFFECT_NAMES
        bool  hitSoundOn = false;
        int   hitSound = 0;
        bool  killSoundOn = false;
        int   killSound = 1;
        int   effectVolume = 70;     // Lootline's own sounds, 0 - 100 %
        bool  killEffectOn = false;
        int   killEffect = 0;
        bool  killHeadshotOnly = false;
        // World tab -> Screen: a colour washing over your screen for a moment when you kill (0 its edges, 1 all of it)
        bool  killFlashOn = false;
        int   killFlashColour = 0x2F7BFF;
        int   killFlashStrength = 45;    // 5 - 100 %
        float killFlashSeconds = 0.6f;   // 0.15 - 3
        int   killFlashStyle = 0;
        // ... a flashbang blinds you in black instead of white (just as blind - easier on the eyes at night)
        bool  blackFlash = false;
        // World tab -> Smoke: smoke grenades in a colour (0xRRGGBB), or each its own bright one
        bool  smokeColourOn = false;
        int   smokeColour = 0x9B30FF;
        bool  smokeRandom = false;
        float rainDarken = 0.22f;        // Rain / Storm: how much darker the sky gets (0 - 0.7; Settings -> Advanced)
        // World tab -> Frost & wet ground (features/world/map_weather): CS2's own map weather on any map
        bool  frostOn = false;
        float frostAmount = 0.0f;        // 0 = the game's own (icy while standing still), else held at this (0 - 1)
        int   frostWho = 0;              // 0 everyone, 1 enemies, 2 my team, 3 only me
        bool  wetOn = false;
        float wetness = 1.0f;            // 0 - 1
        float wetRain = 0.6f;            // 0 - 1
        float wetRipples = 0.6f;         // puddle ripples, 0 - 1
        float wetRippleDirection = 0.0f; // 0 - 360
        float wetDrying = 0.0f;          // 0 - 1
        bool  wetRoofs = false;          // rain / wetness only under the open sky (the map has to have that data)
        bool  wetPlayers = false;        // players look wet (the frost's melt water)
        bool  frostMelt = true;          // indoors the frost melts (CS2's own); off: it stays
        bool  frostIceHits = false;      // enemies you hit ice over for a moment
        bool  frostHealth = false;       // enemies icier the less health they have
        bool  frostPulse = false;        // the frost breathes
        bool  frostKills = false;        // your kills freeze solid
        bool  frostMenuAgent = false;    // the main menu's / previews' characters iced
        std::vector<int> frostWeapons;   // guns iced (definitions; FROST_ANY_KNIFE = every knife) - World -> Frost on guns
        // Settings -> Lootline Online (features/online): Lootline players on your server see each other's gun skins. On by
        // default (Lootline 2); saved as "online_see" - v1.5.7 saved "online_on" = false for everyone, that one is ignored
        bool  onlineOn = true;
        bool  onlineBots = false;        // test: your skins on the bots' guns
        // World tab -> Glowing charms: your charms with CS2's glow outline, in a colour (0xRRGGBB), brightness 10 - 100 %
        bool  charmGlowOn = false;
        int   charmGlowColour = 0x00E5FF;
        int   charmGlowBrightness = 100;
        bool  charmGlowRainbow = false;
        bool  charmGlowPulse = false;
        // Misc -> Name (features/name): your in-game name - everyone sees it
        bool  nameChanger = false;
        std::string customName;
        int   nameAnimation = 0;     // 0 still, 1 scroll, 2 typewriter, 3 cycle (nameList in turn)
        float nameInterval = 1.0f;   // seconds between the animation's frames (0.1 - 10)
        std::vector<std::string> nameList;   // Cycle's names

        // Settings -> Advanced: finer controls for the World / Misc features (the menu's background: each theme's own)
        float weatherHeight = 0.0f;          // added to the effects' height (units, -100 - 300)
        float weatherSpread = 1.0f;          // the copies' spacing x this (0.5 - 2)
        int   weatherCap = 96;               // never more effects than this (8 - 160)
        float weatherBurstRate = 1.0f;       // bursts (Snowfall) / restarts this much more often (0.25 - 4)
        bool  killEffectRandom = false;      // a random effect each kill
        float killEffectHeight = 40.0f;      // above the body's feet (0 - 90)
        float killEffectSeconds = 4.0f;      // then it's removed (1 - 12)
        float hitPitch = 1.0f;               // Lootline's own sounds and your .wav (0.5 - 2)
        float killPitch = 1.0f;
        bool  headshotSoundOn = false;       // another sound for a headshot hit
        int   headshotSound = 1;
        bool  killStreakPitch = false;       // each kill within 5 s plays a little higher
        bool  nameRandomOrder = false;       // Cycle: the names in a random order
        float chameleonSeconds = 5.0f;       // Inventory -> Custom colour -> Chameleon: seconds per step round the wheel (3 - 30)

        // Misc tab: bunnyhop, camera FOV changer, speed meter (see features/movement).
        bool  bhop = false;          // toggled with bhopKey too
        bool  jumpbug = false;       // hold jumpbugKey while falling: the landing turns into a jump, no fall damage
        int   musicVolume = 60;      // music kit previews (Lootline plays them itself), 0 - 100 %
        int   jumpbugKey = 0x05;     // VK_XBUTTON1 (Mouse 4)
        bool  fovChanger = false;    // toggled with fovKey too
        int   bhopKey = 0x75;        // VK_F6 (0 = no key)
        int   fovKey = 0x78;         // VK_F9 (0 = no key)
        int   reapplyKey = 0;        // "Reapply skins" in a match (0 = no key)
        float fov = 110.0f;          // camera FOV, 60-150 (the game's default is 90)
        bool  speedHud = false;      // speed number under the crosshair (Misc tab)
        bool  sniperCrosshair = false;   // your own crosshair on snipers while not scoped (Misc tab)

        // Lootline: "<you> has opened a container and found: <item>" in your own chat for each case you open.
        bool  chatDrops = true;

        bool  showTips = false;      // the grey help lines under the controls (Settings -> Menu)
        bool  upgraderSounds = true; // the upgrader's wheel plays CS2's case sounds (Settings -> Menu)
        bool  reapplyOnSpawn = true; // every spawn: all skins put on again, gloves too (Settings -> In a match)
        bool  patchCameraFix = true;
        bool  autoStrafe = false;    // Misc -> Bunnyhop: in the air, A / D follow the way you turn the mouse // CS2's patch window: the agent turned back one step, so the camera sees the patch spot
        std::vector<float> reapplyTimes{ 0.6f };   // ... when: seconds after the spawn, one reapply each (at most 8)
        bool  shuffleEveryRound = false;   // CS2's loadout shuffle: a new pick every round, not once per match (Settings -> In a match)
        bool  localSpray = true;     // a sprayed Lootline graffiti shows on your screen (Settings -> In a match)
        bool  scoreboardPin = true;  // your equipped Lootline pin next to your name on the scoreboard (Settings -> In a match)
        bool  armoryLootline = true; // CS2's Armory with Lootline's stars: redeems are local (Settings -> Armory)
        // Themes tab: the theme in use (THEME_COUNT: Lootline, Aurora, Windows XP, CS 1.6, Frosted glass) and each theme's own
        // settings (theme_t)
        int   menuStyle = 0;
        std::array<theme_t, THEME_COUNT> themes{ DefaultTheme(0), DefaultTheme(1), DefaultTheme(2), DefaultTheme(3), DefaultTheme(4) };
        int   currency = 0;          // prices shown in (Prices::Currency*; 0 = US dollar)
        bool  cs2Prices = true;      // a Lootline item's price in CS2's inspect popup (under its name)
        bool  cs2PriceTotal = true;  // what all Lootline items are worth, at the top of CS2's inventory
        bool  buyKeysLootline = false;   // CS2's "buy a key" gives Lootline keys, never Steam (Settings -> Prices)

        // The item cards' size on each tab (CARD_TABS: Cases, Add items, Inventory, Upgrader): the pictures and the text
        // on the cards, 1 = the usual. The sliders above each tab's cards.
        std::array<float, 4> cardPicture{ 1.0f, 1.0f, 1.0f, 1.0f };
        std::array<float, 4> cardText{ 1.0f, 1.0f, 1.0f, 1.0f };

        std::vector<recent_skin_t> recentSkins;   // newest first, at most 6
        std::vector<palette_t> palettes;           // the colour library, oldest first, at most 24
        profile_t profile;                         // the Profile tab
    };

    inline menu_t menu{};

    // the theme in use (render thread)
    inline theme_t& CurrentTheme()
    {
        const int index = menu.menuStyle < 0 ? 0 : menu.menuStyle >= THEME_COUNT ? THEME_COUNT - 1 : menu.menuStyle;
        return menu.themes[index];
    }

    struct skin_sticker_t
    {
        bool enabled = false;
        int kit = 0;
        float wear = 0.0f;
        float scale = 1.0f;
        float rotation = 0.0f;
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        int schema = -1;             // the gun's sticker position (Lootline: CS2's sticker popup); -1 = the usual one. Not saved.
    };

    struct skin_keychain_t
    {
        bool enabled = false;
        int id = 0;
        int seed = 0;
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        float offsetZ = 0.0f;
        int sticker = 0;   // a Sticker Slab's sealed sticker ("keychain slot 0 sticker"), 0 = none
    };

    struct item_skin_t
    {
        bool enabled = false;
        int paintKit = 0;
        int seed = 0;
        float wear = 0.0001f;
        bool statTrakEnabled = false;
        bool statTrakReal = true;    // count your real kills (kept in stattrak.json, not in the config)
        int statTrakKills = 0;       // the number shown when statTrakReal is off
        std::uint64_t statTrakItem = 0;   // a Lootline item: its own real count (0 = per weapon + finish); not saved
        bool souvenir = false;       // a gun named "Souvenir ..." (a Lootline souvenir package drop); never with StatTrak
        std::string customName;
        std::array<skin_sticker_t, 6> stickers{};   // sticker slots 0-5
        skin_keychain_t keychain{};
    };

    // One side's loadout.
    struct skin_changer_t
    {
        std::unordered_map<std::uint16_t, item_skin_t> weapons;
        std::uint16_t knifeDefinition = 0;
        std::unordered_map<std::uint16_t, item_skin_t> knives;
        std::uint16_t gloveDefinition = 0;
        std::unordered_map<std::uint16_t, item_skin_t> gloves;
        std::uint16_t agentDefinition = 0;   // agents are ALWAYS per side (see AgentFor)
        std::string agentModel;              // that agent is a Lootline custom model item: its model file
                                             // ("characters/models/x/y.vmdl") is worn instead; "" = the agent's own
    };

    enum : int
    {
        TEAM_T = 0,
        TEAM_CT = 1
    };

    // Everything the skin changer applies (saved in the skin configs). T and CT each have their own loadout; the side
    // you're playing is the one applied. "Copy to CT / T" in the menu fills the other side in one click.
    struct skins_t
    {
        bool enabled = false;
        std::array<skin_changer_t, 2> loadouts{};   // [TEAM_T], [TEAM_CT]
        int musicKit = 0;                           // music_definitions id; 0 = keep your own kit
    };

    inline skins_t skins{};

    // The side the local player is on right now (written by the game thread every frame).
    inline std::atomic_int liveTeam{ TEAM_T };

    // The side the menu is editing. Follows your live side when the menu opens.
    inline int editTeam = TEAM_T;

    inline skin_changer_t& Loadout(int team)
    {
        return skins.loadouts[team == TEAM_CT ? TEAM_CT : TEAM_T];
    }

    // The side you're playing, in the menu's copy (render thread). The game thread uses GameLive() below.
    inline skin_changer_t& Live()
    {
        return Loadout(liveTeam.load(std::memory_order_relaxed));
    }

    // What the menu edits (render thread).
    inline skin_changer_t& Edit()
    {
        return Loadout(editTeam);
    }

    // T agents only fit T, CT agents only fit CT.
    inline std::uint16_t& AgentFor(int team)
    {
        return skins.loadouts[team == TEAM_CT ? TEAM_CT : TEAM_T].agentDefinition;
    }

    // ── The game thread's copy ──────────────────────────────────────────────────────────────────────────────────
    // `skins` belongs to the render thread: the menu inserts into its maps, loading a config / share code / the
    // randomizer rebuild them. std::unordered_map can't be read on one thread while another one inserts (a rehash
    // frees the buckets under the reader) — that was a crash waiting for someone to pick a skin mid-match.
    // So the game thread never touches `skins`: the render thread publishes a copy whenever it changed
    // (PublishSkins, end of every menu frame) and the game thread takes the newest one at the start of its frame
    // (SyncGameSkins) and only ever reads that (Game / GameLive / GameAgentFor).
    namespace detail
    {
        inline std::mutex publishMutex;
        inline skins_t published{};
        inline std::atomic<std::uint64_t> publishedVersion{ 0 };
        inline std::uint64_t publishedHash = 0;

        inline skins_t game{};                    // game thread only
        inline std::uint64_t gameVersion = 0;     // game thread only

        inline void Hash(std::uint64_t& hash, const void* data, std::size_t size)
        {
            const auto* bytes = static_cast<const std::uint8_t*>(data);
            for (std::size_t i = 0; i < size; ++i)
            {
                hash ^= bytes[i];
                hash *= 1099511628211ULL;
            }
        }

        inline void HashSkin(std::uint64_t& hash, std::uint16_t definitionIndex, const item_skin_t& skin)
        {
            Hash(hash, &definitionIndex, sizeof(definitionIndex));
            Hash(hash, &skin.enabled, sizeof(skin.enabled));
            Hash(hash, &skin.paintKit, sizeof(skin.paintKit));
            Hash(hash, &skin.seed, sizeof(skin.seed));
            Hash(hash, &skin.wear, sizeof(skin.wear));
            Hash(hash, &skin.statTrakEnabled, sizeof(skin.statTrakEnabled));
            Hash(hash, &skin.statTrakReal, sizeof(skin.statTrakReal));
            Hash(hash, &skin.statTrakKills, sizeof(skin.statTrakKills));
            Hash(hash, &skin.statTrakItem, sizeof(skin.statTrakItem));   // another copy of the same skin equipped
            Hash(hash, &skin.souvenir, sizeof(skin.souvenir));
            Hash(hash, skin.customName.data(), skin.customName.size());

            // field by field: the structs have padding after their bools
            for (const skin_sticker_t& sticker : skin.stickers)
            {
                Hash(hash, &sticker.enabled, sizeof(sticker.enabled));
                Hash(hash, &sticker.kit, sizeof(sticker.kit));
                Hash(hash, &sticker.wear, sizeof(sticker.wear));
                Hash(hash, &sticker.scale, sizeof(sticker.scale));
                Hash(hash, &sticker.rotation, sizeof(sticker.rotation));
                Hash(hash, &sticker.offsetX, sizeof(sticker.offsetX));
                Hash(hash, &sticker.offsetY, sizeof(sticker.offsetY));
            }

            const skin_keychain_t& keychain = skin.keychain;
            Hash(hash, &keychain.enabled, sizeof(keychain.enabled));
            Hash(hash, &keychain.id, sizeof(keychain.id));
            Hash(hash, &keychain.seed, sizeof(keychain.seed));
            Hash(hash, &keychain.sticker, sizeof(keychain.sticker));
            Hash(hash, &keychain.offsetX, sizeof(keychain.offsetX));
            Hash(hash, &keychain.offsetY, sizeof(keychain.offsetY));
            Hash(hash, &keychain.offsetZ, sizeof(keychain.offsetZ));
        }

        // Order-independent: an unordered_map can iterate differently after a rehash with the same content.
        inline std::uint64_t HashMap(const std::unordered_map<std::uint16_t, item_skin_t>& map)
        {
            std::uint64_t sum = map.size();
            for (const auto& [definitionIndex, skin] : map)
            {
                std::uint64_t hash = 14695981039346656037ULL;
                HashSkin(hash, definitionIndex, skin);
                sum += hash * 0x9E3779B97F4A7C15ULL;
            }
            return sum;
        }

        inline std::uint64_t HashSkins(const skins_t& value)
        {
            std::uint64_t hash = 14695981039346656037ULL;
            Hash(hash, &value.enabled, sizeof(value.enabled));
            Hash(hash, &value.musicKit, sizeof(value.musicKit));

            for (const skin_changer_t& loadout : value.loadouts)
            {
                Hash(hash, &loadout.knifeDefinition, sizeof(loadout.knifeDefinition));
                Hash(hash, &loadout.gloveDefinition, sizeof(loadout.gloveDefinition));
                Hash(hash, &loadout.agentDefinition, sizeof(loadout.agentDefinition));
                Hash(hash, loadout.agentModel.data(), loadout.agentModel.size());
                const std::uint64_t maps[3] = { HashMap(loadout.weapons), HashMap(loadout.knives), HashMap(loadout.gloves) };
                Hash(hash, maps, sizeof(maps));
            }

            return hash;
        }
    }

    // Render thread: hand the game thread a copy if anything changed. Cheap when nothing did (a hash).
    inline void PublishSkins(bool force = false)
    {
        const std::uint64_t hash = detail::HashSkins(skins);

        if (!force && hash == detail::publishedHash && detail::publishedVersion.load(std::memory_order_relaxed) != 0)
            return;

        {
            std::lock_guard lock(detail::publishMutex);
            detail::published = skins;
        }

        detail::publishedHash = hash;
        detail::publishedVersion.fetch_add(1, std::memory_order_release);
    }

    // Game thread, start of its frame: take the newest published copy.
    inline void SyncGameSkins()
    {
        const std::uint64_t version = detail::publishedVersion.load(std::memory_order_acquire);

        if (version == detail::gameVersion)
            return;

        std::lock_guard lock(detail::publishMutex);
        detail::game = detail::published;
        detail::gameVersion = version;
    }

    // Game thread only.
    inline const skins_t& Game() { return detail::game; }
    inline const skin_changer_t& GameLive() { return detail::game.loadouts[liveTeam.load(std::memory_order_relaxed) == TEAM_CT ? TEAM_CT : TEAM_T]; }
    inline std::uint16_t GameAgentFor(int team) { return detail::game.loadouts[team == TEAM_CT ? TEAM_CT : TEAM_T].agentDefinition; }
}
