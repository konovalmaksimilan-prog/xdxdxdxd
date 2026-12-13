#pragma once

#include <functional>
#include <span>
#include <string>

#include "../../../../external/imgui/imgui.h"

// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// Unboxer's own UI in one of the Themes tab's themes (SetTheme): Lootline (dark, gold, rounded), Aurora (see-through
// indigo glass), Windows XP (Luna), CS 1.6 / old Steam (olive, bevelled) or Frosted glass (the game blurred behind
// see-through panels). Everything is drawn here; the pages only lay things out. Render thread only.
// ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
namespace UI
{
    namespace Col
    {
        // the surfaces and text: Lootline's below, Aurora's set by SetStyle
        inline ImU32 Background = IM_COL32(13, 14, 18, 255);
        inline ImU32 Header = IM_COL32(18, 19, 25, 255);
        inline ImU32 Panel = IM_COL32(21, 23, 29, 255);
        inline ImU32 Raised = IM_COL32(29, 32, 40, 255);
        inline ImU32 Hover = IM_COL32(38, 42, 52, 255);
        inline ImU32 Border = IM_COL32(43, 47, 58, 255);
        inline ImU32 Text = IM_COL32(236, 237, 241, 255);
        inline ImU32 TextDim = IM_COL32(136, 142, 156, 255);
        inline ImU32 TextFaint = IM_COL32(92, 97, 110, 255);
        // CS 1.6's bevels (the lit top-left / the dark bottom-right edge), glass's top highlight; popups (always solid)
        inline ImU32 Light = IM_COL32(60, 64, 76, 255);
        inline ImU32 Shadow = IM_COL32(6, 7, 9, 255);
        inline ImU32 Popup = IM_COL32(29, 32, 40, 255);
        // the accent (selected tab, primary buttons, switches, sliders...): gold, or the user's own - Settings -> Menu ->
        // "Menu colour" sets it every frame through SetAccent (render thread)
        inline constexpr ImU32 DefaultAccent = IM_COL32(236, 180, 60, 255);
        inline ImU32 Accent = DefaultAccent;
        inline ImU32 AccentHot = IM_COL32(250, 202, 96, 255);   // a lighter accent (hover)
        inline ImU32 OnAccent = IM_COL32(28, 20, 6, 255);       // text on the accent: dark on a light one, light on a dark one
        inline constexpr ImU32 Danger = IM_COL32(230, 76, 80, 255);
        inline constexpr ImU32 Success = IM_COL32(70, 206, 128, 255);
        inline constexpr ImU32 Warning = IM_COL32(242, 152, 62, 255);
    }

    ImU32 WithAlpha(ImU32 color, float alpha);

    // fonts (Segoe UI text + Material Symbols icons merged in, Bahnschrift headings; Outfit if those are missing)
    inline ImFont* FontText = nullptr;
    inline ImFont* FontSemibold = nullptr;
    inline ImFont* FontHeading = nullptr;

    void LoadFonts();
    void ApplyStyle();    // colours / rounding of the few stock ImGui widgets still used (text inputs, combos, popups)
    // The accent colour (opaque): Col::Accent / AccentHot / OnAccent and the stock widgets' accent colours. Same colour = nothing.
    void SetAccent(ImU32 color);

    // ── themes (the Themes tab) ──
    enum : int { THEME_LOOTLINE = 0, THEME_AURORA = 1, THEME_XP = 2, THEME_CLASSIC = 3, THEME_GLASS = 4, THEME_COUNT = 5 };
    inline int Theme = THEME_LOOTLINE;
    inline bool Aurora = false;       // Theme == THEME_AURORA
    inline bool BlurBehind = false;   // the menu's window is drawn see-through over the blurred game (Backdrop)
    // A theme's surfaces and text, made from its window colour `main` (0xRRGGBB, its hue kept) and how solid it is
    // (`opacity`, 0.4 - 1: the game shows through). Light main colours get dark text.
    struct Palette
    {
        ImU32 background, header, panel, raised, hover, border, text, textDim, textFaint, light, shadow, popup;
    };
    Palette ThemePalette(int theme, ImU32 main, float opacity);
    // The theme put on: its palette (Col), corners, fonts (XP / CS 1.6: Tahoma) and the stock widgets' colours. blurBehind:
    // the window's own background left out (the menu draws the blurred game and its tint). Call every frame before
    // SetAccent (cheap when nothing changed).
    void SetTheme(int theme, ImU32 main, float opacity, bool blurBehind);
    // A miniature of `theme` - its window, tabs, a panel, cards, a button and a switch - in [min, max] (the Themes tab's
    // picker), in its own colours.
    void ThemePreview(ImDrawList* draw, const ImVec2& min, const ImVec2& max, int theme, ImU32 main, ImU32 accent, float opacity);
    // The theme's corner radius for a Lootline radius of r px (scaled): CS 1.6 square, XP small, glass rounder.
    float Round(float r);
    // CS 1.6's bevel: raised (lit top-left, dark bottom-right) or sunken (the other way round).
    void Bevel(ImDrawList* draw, const ImVec2& min, const ImVec2& max, bool raised);
    // A vertical gradient fill (rounded like AddRectFilled).
    void Gradient(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImU32 top, ImU32 bottom, float rounding,
        ImDrawFlags corners = 0);
    // XP / CS 1.6 / glass draw a button face like this (the menu's own caption buttons use it too). kind: Kind as int.
    void ButtonFace(ImDrawList* draw, const ImVec2& min, const ImVec2& max, int kind, float hover, bool held, float alpha);
    // the theme's extras, set by the menu every frame from the theme's settings: the light sweep over a hovered tab, over
    // a hovered card; reduced motion = nothing moves (no sweeps; the stars, rays and lights stand still).
    inline bool AuroraTabSweep = true;
    inline bool AuroraCardSheen = true;
    inline bool ReducedMotion = false;
    // Settings -> Advanced: the stars' size / twinkle / colour (0 the accent .. 1 white) and shooting stars; the god rays'
    // count, strength, speed, width, where they start (0 top left, 1 top middle, 2 top right), the glow there and dust
    // drifting in them; the northern lights' strength and speed. Set by the menu every frame.
    inline float StarSize = 1.0f;
    inline float StarTwinkle = 1.0f;
    inline float StarWhite = 0.0f;
    inline bool ShootingStars = true;
    inline float ShootingRate = 1.0f;
    inline int RayCount = 5;
    inline float RayStrength = 1.0f;
    inline float RaySpeed = 1.0f;
    inline float RayWidth = 1.0f;
    inline int RaySource = 1;
    inline bool RayGlow = true;
    inline bool RayDust = true;
    inline float LightsStrength = 1.0f;
    inline float LightsSpeed = 1.0f;
    // Aurora's light sweep across [min, max] when it's just been hovered (once per hover). id: the item's.
    // rounding: the box's corner radius (the band is kept out of the corners); < 0 = the tabs' 8 px
    void Sheen(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImGuiID id, bool hovered, float rounding = -1.0f);
    // Aurora's stars drifting across [min, max] (behind the pages): density 0..1, speed 0.05..5 (0.55 = the usual).
    void Stars(ImDrawList* draw, const ImVec2& min, const ImVec2& max, float density, float speed);
    // God rays fanning down from the top edge of [min, max] (RaySource), in `tint`, slowly breathing.
    void GodRays(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImU32 tint);
    // Northern lights: two soft curtains of colour waving across the upper part of [min, max].
    void NorthernLights(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImU32 first, ImU32 second);
    // Text with its letters spaced out ("A U R O R A"); returns its width (draw = nullptr: measure only).
    float SpacedText(ImDrawList* draw, ImFont* font, float size, const ImVec2& pos, ImU32 color, const char* text, float spacing);
    // A side bar tab: an icon on a rounded tile, the name next to it; the selected one lit up. width x height. iconOnly:
    // just the tile (the name shows when you point at it).
    bool SideTab(const char* label, ImWchar icon, bool selected, float width, float height, bool iconOnly = false);

    // fonts as loaded (SetTheme points FontText / FontSemibold / FontHeading at these or at Tahoma)
    inline ImFont* FontTextBase = nullptr;
    inline ImFont* FontSemiboldBase = nullptr;
    inline ImFont* FontHeadingBase = nullptr;
    inline ImFont* FontRetro = nullptr;        // Tahoma (XP, CS 1.6), null if Windows has none
    inline ImFont* FontRetroBold = nullptr;

    // ── layout ──
    // A rounded panel. height 0 = as tall as its content. title: small caps line at the top (already translated).
    bool BeginPanel(const char* id, const ImVec2& size = ImVec2(0.0f, 0.0f), const char* title = nullptr, bool scroll = false);
    void EndPanel();
    void SectionTitle(const char* text);              // caps, dim, with a line — inside a panel
    // A tip (grey, wrapped): only while Settings -> Menu -> "Show tips" is on (ShowTips).
    void Hint(const char* text);
    // The same look, always shown: what tells you the state of things (loading, nothing found...).
    void Note(const char* text);
    inline bool ShowTips = false;   // Config::menu.showTips, set by Menu::render every frame
    void Gap(float pixels = 8.0f);

    // ── controls (labels are translated here; "##id" suffixes are hidden) ──
    enum class Kind { Primary, Secondary, Danger, Ghost };
    bool Button(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f), Kind kind = Kind::Secondary, bool enabled = true);
    bool IconButton(const char* id, ImWchar icon, float size, const char* tooltip = nullptr);
    bool Toggle(const char* label, bool* value, bool enabled = true);
    bool Segmented(const char* id, std::span<const char* const> options, int* selected);
    bool Slider(const char* id, const char* label, float* value, float minValue, float maxValue, const char* valueText);
    bool Stepper(const char* id, const char* label, int* value, int minValue, int maxValue);
    // The same for a float (a skin's float): label left, [- value +] right; click the number and type any value.
    bool FloatField(const char* id, const char* label, float* value, float minValue, float maxValue, float step, const char* format);
    // A toggle row with a small key button left of its switch ("F6"): returns the toggle's click, keyClicked the key's.
    bool ToggleKey(const char* label, bool* value, const char* keyText, bool keyActive, bool* keyClicked);
    bool Search(const char* id, const char* hint, std::string* text);
    void Status(bool ok, const char* text, const char* tooltip = nullptr);
    void Chip(const char* text, ImU32 color);

    // ── item cards ──
    struct CardImage
    {
        ImTextureID texture = 0;
        float width = 0.0f;
        float height = 0.0f;
        ImU32 tint = IM_COL32_WHITE;   // multiplied in (a coloured graffiti's white picture)
    };

    struct Grid
    {
        int columns = 1;
        float width = 0.0f;
        int index = 0;
    };

    // The cards' size on the tab being drawn (each tab has its own - CardSizeRow, the sliders above its cards): the
    // pictures (how wide a card is: MakeGrid / MakeGridFitting) and the text on the cards. 1 = the usual. The menu sets
    // them before each page; render thread.
    inline float CardPictureScale = 1.0f;
    inline float CardTextScale = 1.0f;
    // Those two sliders on one slim line at the right ("Pictures 100%  Text size 100%  reset"). True = changed.
    bool CardSizeRow(const char* id, float* picture, float* text);

    Grid MakeGrid(float minWidth);
    // A card's height for a width (Card's layout).
    [[nodiscard]] float CardHeight(float width);
    // A grid for `count` cards: as big as they can get (up to maxWidth) while all of them still fit in the space left
    // below; a long list keeps minWidth cards.
    Grid MakeGridFitting(int count, float minWidth, float maxWidth);
    void NextCell(Grid& grid);

    // The picture is asked for only when the card is on screen. rarity 0 = no colour strip. badge: a small tag in the
    // picture's corner (already translated), e.g. "IN CASE".
    bool Card(const char* id, float width, const std::string& title, const std::string& subtitle, ImU32 rarity, bool selected,
        const std::function<CardImage()>& image, const char* badge = nullptr, ImU32 badgeColor = Col::Success);

    void DrawImage(ImDrawList* draw, const CardImage& image, const ImVec2& min, const ImVec2& max);
    // The backdrop behind an item, like CS2's loadout card: the rarity colour strong on the left fading into `base` (the
    // colour under it) on the right, a soft light from the top left and a faint diagonal mesh. strength 0..1.
    void RarityBackdrop(ImDrawList* draw, const ImVec2& min, const ImVec2& max, ImU32 rarity, ImU32 base, float strength, float rounding,
        ImDrawFlags corners = ImDrawFlags_RoundCornersAll);
    std::string Fit(const char* text, ImFont* font, float size, float width);   // "Long name..." within width

    // ── top bar ──
    void Logo(ImDrawList* draw, const ImVec2& min, float size);
    // A tab in a bar on top: its icon and name (iconOnly: just the icon, the name when you point at it). The width it
    // takes: TopTabWidth.
    bool TopTab(const char* label, ImWchar icon, bool selected, float height, bool iconOnly = false);
    float TopTabWidth(const char* label, bool iconOnly);

    // ── pop-ups (Notify) ──
    ImVec2 ToastSize(const char* text, float wrapWidth);
    void Toast(ImDrawList* draw, const ImVec2& min, const ImVec2& max, const char* text, float wrapWidth, ImU32 accent, float alpha);
}
