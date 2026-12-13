#include "menu.h"

#include <cmath>
#include <cstring>
#include <string>

#include "unboxer/unboxer_menu.h"
#include "settings/settings.h"
#include "misc/misc.h"
#include "world/world_page.h"
#include "advanced/advanced.h"
#include "themes/themes_page.h"
#include "../features/view/backdrop.h"
#include "../features/skinchanger/workshop_models.h"
#include "../features/skinchanger/model_check.h"
#include "../features/model_preview/model_preview_widget.h"
#include "../features/unboxer/leem.h"
#include "../features/effects/effects.h"
#include "../features/world/world.h"
#include "../features/world/combat_fx.h"
#include "../features/view/stretch.h"
#include "../features/movement/movement.h"
#include "../config/config.h"
#include "../config/configmanager.h"
#include "../features/skinchanger/stattrak_tracker.h"
#include "../features/unboxer/local_spray.h"
#include "../features/unboxer/prices.h"
#include "../features/unboxer/unboxer.h"
#include "skinchanger/images/skin_images.h"
#include "notify.h"
#include "brand.h"
#include "../features/profile/profile.h"
#include "../features/skinchanger/skinchanger.h"

namespace
{
    enum Tab : int
    {
        TabCases = 0,
        TabAddItems,
        TabInventory,
        TabUpgrader,
        TabMisc,
        TabSettings,
        TabProfile,   // shown after Upgrader (MENU_TABS); last here so the others keep their numbers
        TabWorld,     // shown before Misc
        TabAdvanced,  // shown after Settings
        TabThemes,    // shown after Advanced
    };
}

Menu::Menu() : activeTab(TabCases), showMenu(false) {}

int* MenuState::KeyFor(int target)
{
    switch (target)
    {
    case KeyMenu: return &Config::menu.menuKey;
    case KeyBhop: return &Config::menu.bhopKey;
    case KeyFov: return &Config::menu.fovKey;
    case KeyReapply: return &Config::menu.reapplyKey;
    case KeyJumpbug: return &Config::menu.jumpbugKey;
    default: return nullptr;
    }
}

const char* MenuState::KeyName(int vk)
{
    static char name[64];

    switch (vk)
    {
    case 0: return tr("none");
    case VK_XBUTTON1: return "Mouse 4";
    case VK_XBUTTON2: return "Mouse 5";
    case VK_MBUTTON:  return "Mouse 3";
    default: break;
    }

    UINT scanCode = MapVirtualKeyA(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
    LONG lParam = static_cast<LONG>(scanCode << 16);

    switch (vk) // extended keys need bit 24 or GetKeyNameText returns the numpad name
    {
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_RCONTROL: case VK_RMENU:
    case VK_DIVIDE: case VK_NUMLOCK:
        lParam |= 1 << 24;
        break;
    default:
        break;
    }

    if (GetKeyNameTextA(lParam, name, sizeof(name)) > 0)
        return name;

    snprintf(name, sizeof(name), "Key 0x%02X", vk);
    return name;
}

void MenuState::KeyButton(const char* id, int target)
{
    const int* key = KeyFor(target);
    const bool capturing = capturingKey.load() == target;
    char label[128];
    snprintf(label, sizeof(label), "%s: %s##%s", tr(target == KeyMenu ? "Menu key" : "Key"), capturing ? tr("press a key...") :
        KeyName(key ? *key : 0), id);

    if (UI::Button(label, ImVec2(-1.0f, 0.0f), capturing ? UI::Kind::Primary : UI::Kind::Secondary))
        capturingKey.store(capturing ? KeyNone : target);
}

bool MenuState::KeyToggle(const char* label, bool* value, int target)
{
    const int* key = KeyFor(target);
    const bool capturing = capturingKey.load() == target;
    bool keyClicked = false;
    const bool toggled = UI::ToggleKey(label, value, capturing ? tr("press a key...") : KeyName(key ? *key : 0), capturing, &keyClicked);

    if (keyClicked)
        capturingKey.store(capturing ? KeyNone : target);

    return toggled;
}

void MenuState::KeyChip(const char* id, int target, float width)
{
    const int* key = KeyFor(target);
    const bool capturing = capturingKey.load() == target;
    char label[128];
    snprintf(label, sizeof(label), "%s##%s", capturing ? tr("press a key...") : KeyName(key ? *key : 0), id);

    if (UI::Button(label, ImVec2(width, 0.0f), capturing ? UI::Kind::Primary : UI::Kind::Secondary))
        capturingKey.store(capturing ? KeyNone : target);

    if (ImGui::IsItemHovered() && !capturing)
        ImGui::SetTooltip("%s", tr("Click, then press a key. Esc cancels, Backspace clears."));
}

void Menu::init(HWND& window, ID3D11Device* pDevice, ID3D11DeviceContext* pContext, ID3D11RenderTargetView*)
{
    gameWindow = window;

    // Menu settings (language, scale, key, display mode...) are restored on every inject.
    internal_config::ConfigManager::LoadMenuSettings();
    g_Language = Config::menu.language;
    StatTrakTracker::Load();   // real StatTrak kill counts of equipped skins (stattrak.json)

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags = ImGuiConfigFlags_NoMouseCursorChange;
    io.IniFilename = nullptr;

    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX11_Init(pDevice, pContext);

    UI::LoadFonts();
    UI::ApplyStyle();
}

void Menu::CenterCursor()
{
    if (!gameWindow)
        return;

    RECT clientRect{};
    if (!GetClientRect(gameWindow, &clientRect))
        return;

    POINT center{ (clientRect.right - clientRect.left) / 2, (clientRect.bottom - clientRect.top) / 2 };
    if (!ClientToScreen(gameWindow, &center))
        return;

    SetCursorPos(center.x, center.y);
}

void Menu::render()
{
    SkinImages::BeginFrame();   // new pictures: a few ms of loading a frame, never a freeze
    LoadingScreen::ReadyHint(showMenu);   // "Press <key> to open", right after loading

    // Leem's "Lootline" button: the menu opens
    if (Leem::TakeOpenMenu() && !showMenu)
        toggleMenu();
    g_Language = Config::menu.language;
    UI::ShowTips = Config::menu.showTips;

    // the look (the Themes tab): the theme in use with its own settings; blur: the game behind blurred (from the next frame
    // once the menu is open - Backdrop copies the frame in Present)
    const Config::theme_t& theme = Config::CurrentTheme();
    const auto rgbOf = [](int rgb) { return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255); };
    Backdrop::SetWanted(showMenu && theme.blur, theme.blurStrength);
    UI::SetTheme(Config::menu.menuStyle, rgbOf(theme.main), static_cast<float>(theme.opacity) / 100.0f, theme.blur && Backdrop::Ready());
    UI::AuroraTabSweep = theme.tabSweep;
    UI::AuroraCardSheen = theme.cardSheen;
    UI::ReducedMotion = theme.reducedMotion;
    UI::StarSize = theme.starSize;            // Themes -> Background details
    UI::StarTwinkle = theme.starTwinkle;
    UI::StarWhite = theme.starWhite;
    UI::ShootingStars = theme.shootingStars;
    UI::ShootingRate = theme.shootingRate;
    UI::RayCount = theme.rayCount;
    UI::RayStrength = theme.rayStrength;
    UI::RaySpeed = theme.raySpeed;
    UI::RayWidth = theme.rayWidth;
    UI::RaySource = theme.raySource;
    UI::RayGlow = theme.rayGlow;
    UI::RayDust = theme.rayDust;
    UI::LightsStrength = theme.lightsStrength;
    UI::LightsSpeed = theme.lightsSpeed;

    // the accent: the theme's colour, or cycling through the colours (~12 s a round)
    if (theme.accentRgb)
    {
        const float hue = static_cast<float>(GetTickCount64() % 12000ull) / 12000.0f;
        float r = 0.0f, g = 0.0f, b = 0.0f;
        ImGui::ColorConvertHSVtoRGB(hue, 0.62f, 0.96f, r, g, b);
        UI::SetAccent(ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, 1.0f)));
    }
    else
    {
        UI::SetAccent(rgbOf(theme.accent));
    }

    const ImVec2 display = ImGui::GetIO().DisplaySize;

    // Alt-tabbed / minimized: the game window shrinks to (almost) nothing. Draw nothing and leave the layout alone.
    const bool minimized = display.x < 320.0f || display.y < 240.0f;

    const float autoScale = std::clamp(display.y / 1080.0f, 0.6f, 2.0f);   // Auto: follow the game resolution
    const float baseScale = Config::menu.scaleMode == 0 ? autoScale : 1.0f;
    const float scale = std::clamp(baseScale * Config::menu.uiScale, 0.4f, 3.0f);

    if (!minimized)
    {
        UiScale::Update(scale);
        ImGui::GetStyle().FontScaleMain = scale * Config::menu.fontScale;
    }

    // Case list (retried until the game has it), ★ pool for random drops — menu open or not.
    Unboxer::TickRenderThread();
    Prices::TickUpdate();   // Settings -> Update prices: the saved price list, once it's in Downloads

    // Equipped items → the skin changer's loadout (only when the equipment changed), handed to the game thread
    // (only when something changed: a hash). StatTrak kills are saved now and then.
    Unboxer::SyncLoadout();
    Stretch::Draw();          // Misc -> View's stretch: the game's frame, stretched (first - everything else on top)
    World::DrawOverlay();
    CombatFx::DrawOverlay();   // your bullet tracers, your damage numbers     // the rain, Storm's lightning, the black flashbang (behind the menu)
    Effects::DrawOverlay();   // the kill flash, Storm's thunder

    // the hotkeys (bunnyhop / FOV / reapply) + the on-screen speed, menu open or not
    if (Movement::RenderThreadTick())
    {
        Unboxer::ReapplyInMatch();
        Notify::Push(tr("Skins reapplied"));
    }
    Unboxer::SetChatDrops(Config::menu.chatDrops);
    Unboxer::SetReapplyOnSpawn(Config::menu.reapplyOnSpawn, Config::menu.reapplyTimes);
    Unboxer::SetShuffleEveryRound(Config::menu.shuffleEveryRound);
    Profile::Publish(Config::menu.profile);   // the Profile tab: what CS2 shows as your ranks / level / medals
    TickViewSettings();                       // Misc -> View: the aspect ratio
    SkinChanger::SetCustomPlayerModel(Config::menu.playerModelOn ? Config::menu.playerModel : std::string());   // World -> Player model
    Unboxer::SetScoreboardPin(Config::menu.scoreboardPin);
    Unboxer::SetArmoryEnabled(Config::menu.armoryLootline);
    Unboxer::SetBuyKeys(Config::menu.buyKeysLootline);
    Unboxer::SetGamePricesEnabled(Config::menu.cs2Prices || Config::menu.cs2PriceTotal);
    PublishGamePrices();   // Lootline's prices in CS2's inspect popup / inventory (every 2 s, changes only)
    LocalSpray::SetOptions(Config::menu.localSpray);
    Prices::SetCurrency(Config::menu.currency);
    Config::PublishSkins();
    StatTrakTracker::SaveIfDirty();

    // Auto-save menu settings shortly after the last change (not on every slider tick).
    if (const unsigned long long dirty = MenuState::dirtySinceMs.load(); dirty != 0 && GetTickCount64() - dirty > 600)
    {
        MenuState::dirtySinceMs.store(0);
        internal_config::ConfigManager::SaveMenuSettings();
    }

    // the 3D preview (Add items, Inventory, a Cases Contents pop-up, World -> Player model) only lives while one of those
    // tabs is on screen
    const bool itemsPreview = !minimized && showMenu && (activeTab == TabAddItems || activeTab == TabInventory || activeTab == TabCases);
    KeepAddItemsPreview(itemsPreview);
    KeepWorldPreview(!minimized && showMenu && activeTab == TabWorld, itemsPreview);
    WorkshopModels::Tick();   // reading the Workshop downloads / copying a model out of one
    ModelPreviewWidget::SetAutoSpin(Config::menu.previewSpin);

    static bool approvedSent = false;   // the models you marked "Model is OK" (saved settings) -> ModelCheck, once
    if (!approvedSent)
    {
        approvedSent = true;
        ModelCheck::SetApproved(Config::menu.approvedModels);
    }

    if (minimized)
        return;

    Notify::Render();

    if (!showMenu)
    {
        openedAt = -1.0;
        return;
    }

    // Fade + a small rise on open.
    if (openedAt < 0.0)
        openedAt = ImGui::GetTime();

    float fade = 1.0f;
    if (Config::menu.animations)
    {
        const float duration = std::max(0.05f, Config::menu.animSpeed);
        fade = std::clamp(static_cast<float>((ImGui::GetTime() - openedAt) / duration), 0.0f, 1.0f);
        fade = 1.0f - (1.0f - fade) * (1.0f - fade);
    }
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade);

    // Size = the configured size x UI scale, always kept inside the visible display (4:3 / small resolutions).
    const ImVec2 maxSize(std::max(1.0f, display.x * 0.98f), std::max(1.0f, display.y * 0.98f));
    const ImVec2 minSize(std::min(S(760.0f), maxSize.x), std::min(S(480.0f), maxSize.y));
    const ImVec2 wantSize(
        std::clamp(Config::menu.width * scale, minSize.x, maxSize.x),
        std::clamp(Config::menu.height * scale, minSize.y, maxSize.y));

    const bool sizeFromConfig = MenuState::resetSizePending.load()
        || appliedWidth != Config::menu.width || appliedHeight != Config::menu.height || appliedScale != scale;

    if (sizeFromConfig)
        ImGui::SetNextWindowSize(wantSize, ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints(minSize, maxSize);

    if (firstShow || MenuState::centerPending.load())
        ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("Lootline###UnboxerMenu", &showMenu, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();

    if (centerCursorPending)
    {
        CenterCursor();
        centerCursorPending = false;
    }

    // Size bookkeeping: remember what we applied, and adopt a drag-resize by the user as the new menu size.
    const ImVec2 windowSize = ImGui::GetWindowSize();
    MenuState::windowCenter = ImVec2(ImGui::GetWindowPos().x + windowSize.x * 0.5f, ImGui::GetWindowPos().y + windowSize.y * 0.5f);
    if (sizeFromConfig)
    {
        appliedWidth = Config::menu.width;
        appliedHeight = Config::menu.height;
        appliedScale = scale;
    }
    else if (lastWindowSize.x > 0.0f &&
        (std::fabs(windowSize.x - lastWindowSize.x) > 0.5f || std::fabs(windowSize.y - lastWindowSize.y) > 0.5f))
    {
        Config::menu.width = std::clamp(windowSize.x / scale, 700.0f, 1800.0f);
        Config::menu.height = std::clamp(windowSize.y / scale, 420.0f, 1200.0f);
        appliedWidth = Config::menu.width;
        appliedHeight = Config::menu.height;
        MenuState::MarkDirty();
    }
    lastWindowSize = windowSize;
    MenuState::resetSizePending.store(false);
    MenuState::centerPending.store(false);
    firstShow = false;

    // The frame, each theme its own: Lootline's header (60); Aurora's slim bar (48) and the page's title under it (62); XP's
    // blue title bar (32), its tabs on the beige under it and a status bar at the bottom; CS 1.6's bar (36) and its tabs;
    // glass's bar (58). The tabs (Themes -> the theme's "Tabs"): on top, or down a side bar on the left / right.
    const int look = UI::Theme;
    const int tabsAt = std::clamp(theme.tabs, 0, 2);
    const float sideWidth = tabsAt == 0 ? 0.0f : theme.iconsOnly ? S(72.0f) : S(196.0f);
    const float pageLeft = tabsAt == 1 ? sideWidth : 0.0f;
    const float pageRight = tabsAt == 2 ? sideWidth : 0.0f;
    float headerHeight = S(60.0f), titleHeight = 0.0f, footerHeight = 0.0f;

    switch (look)
    {
    case UI::THEME_AURORA:
        headerHeight = S(48.0f);
        titleHeight = S(62.0f);
        break;
    case UI::THEME_XP:
        headerHeight = S(32.0f) + (tabsAt == 0 ? S(36.0f) : S(8.0f));
        footerHeight = S(26.0f);
        break;
    case UI::THEME_CLASSIC:
        headerHeight = S(36.0f) + (tabsAt == 0 ? S(30.0f) : S(4.0f));
        break;
    case UI::THEME_GLASS:
        headerHeight = S(58.0f);
        break;
    default:
        break;
    }

    const ImVec2 windowPos = ImGui::GetWindowPos();
    RenderBackdrop(headerHeight);

    switch (look)
    {
    case UI::THEME_AURORA:
        RenderAuroraFrame(headerHeight, titleHeight, pageLeft, tabsAt == 0);
        break;
    case UI::THEME_XP:
        RenderXpFrame(headerHeight, footerHeight, pageLeft, pageRight, tabsAt == 0);
        break;
    case UI::THEME_CLASSIC:
        RenderClassicFrame(headerHeight, pageLeft, pageRight, tabsAt == 0);
        break;
    case UI::THEME_GLASS:
        RenderGlassFrame(headerHeight, tabsAt == 0);
        break;
    default:
        RenderHeader(headerHeight, tabsAt == 0);
        break;
    }

    if (tabsAt != 0)
        RenderSideTabs(tabsAt == 1 ? windowPos.x : windowPos.x + windowSize.x - sideWidth, windowPos.y + headerHeight, sideWidth, footerHeight);

    // the item cards' size, each tab with cards its own (Config::menu.cardPicture / cardText [Cases, Add items, Inventory,
    // Upgrader]): the two sliders over the tab, then its cards drawn at that size
    const int cardTab = activeTab == TabCases ? 0 : activeTab == TabAddItems ? 1 : activeTab == TabInventory ? 2 : activeTab == TabUpgrader ? 3 : -1;

    if (UI::Aurora && cardTab >= 0)
    {
        // Aurora: at the right of the page's title (a line of their own left a big gap under the title)
        const float rowHeight = S(24.0f);
        ImGui::SetCursorScreenPos(ImVec2(windowPos.x + pageLeft + S(16.0f), windowPos.y + headerHeight + (titleHeight - rowHeight) * 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

        if (ImGui::BeginChild("##title_tools", ImVec2(std::max(1.0f, windowSize.x - pageLeft - pageRight - S(32.0f)), rowHeight), ImGuiChildFlags_None,
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            if (UI::CardSizeRow("##card_size", &Config::menu.cardPicture[cardTab], &Config::menu.cardText[cardTab]))
                MenuState::MarkDirty();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }

    // ── the page ──
    ImGui::SetCursorScreenPos(ImVec2(windowPos.x + pageLeft, windowPos.y + headerHeight + titleHeight));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, S(16.0f, 16.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, S(10.0f, 10.0f));

    if (ImGui::BeginChild("##page", ImVec2(pageRight > 0.0f ? -pageRight : 0.0f, footerHeight > 0.0f ? -footerHeight : 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground))
    {
        if (!UI::Aurora && cardTab >= 0 && UI::CardSizeRow("##card_size", &Config::menu.cardPicture[cardTab], &Config::menu.cardText[cardTab]))
            MenuState::MarkDirty();

        UI::CardPictureScale = cardTab >= 0 ? Config::menu.cardPicture[cardTab] : 1.0f;
        UI::CardTextScale = cardTab >= 0 ? Config::menu.cardText[cardTab] : 1.0f;

        switch (activeTab)
        {
        case TabCases:
            RenderCasesPage();
            break;
        case TabAddItems:
            RenderAddItemsPage();
            break;
        case TabInventory:
            RenderMyItemsPage();
            break;
        case TabUpgrader:
            RenderUpgraderPage();
            break;
        case TabProfile:
            RenderProfilePage();
            break;
        case TabWorld:
            RenderWorldPage();
            break;
        case TabMisc:
            RenderMiscPage();
            break;
        case TabSettings:
            RenderSettingsEditor();
            break;
        case TabAdvanced:
            RenderAdvancedPage();
            break;
        case TabThemes:
            RenderThemesPage();
            break;
        default:
            activeTab = TabCases;
            break;
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    Brand::Check(windowPos, ImVec2(windowPos.x + windowSize.x, windowPos.y + windowSize.y), 0x0F7EB598u);
    ImGui::End();
    ImGui::PopStyleVar();
}

namespace
{
    struct TabInfo { const char* label; ImWchar icon; int id; };

    constexpr TabInfo MENU_TABS[] = {
        { "Cases##tab", ICON_CASES, TabCases },
        { "Add items##tab", ICON_ADD_ITEMS, TabAddItems },
        { "Inventory##tab", ICON_INVENTORY, TabInventory },
        { "Upgrader##tab", ICON_UPGRADER, TabUpgrader },
        { "Profile##tab", ICON_PROFILE, TabProfile },
        { "World##tab", ICON_WORLD, TabWorld },
        { "Misc##tab", ICON_MISC, TabMisc },
        { "Settings##tab", ICON_SETTINGS, TabSettings },
        { "Themes##tab", ICON_THEMES, TabThemes },
    };

    constexpr int FEATURE_TABS = 5;   // the side bar's first group ("Features"); the rest is "More"

    // "Cases##tab" -> "Cases", translated
    std::string TabName(const char* label)
    {
        const char* end = std::strstr(label, "##");
        return tr((end ? std::string(label, end) : std::string(label)).c_str());
    }
}

namespace
{
    struct StatusLine
    {
        bool ready = false;
        const char* text = "";
        std::string error;
    };

    StatusLine CurrentStatus()
    {
        const Unboxer::Status status = Unboxer::GetStatus();
        StatusLine line;
        line.ready = status.resolved && status.panoramaReady && status.inventoryReady && status.casesReady;
        line.text = !status.resolved || !status.panoramaReady ? "Game update broke something" :
            !status.inventoryReady ? "Waiting for inventory" : !status.casesReady ? "Reading cases" : "Ready";
        line.error = status.error;
        return line;
    }

    // the page's name ("Cases"), translated
    std::string CurrentTabName(int activeTab)
    {
        for (const TabInfo& tab : MENU_TABS)
            if (tab.id == activeTab)
                return TabName(tab.label);

        return TabName(MENU_TABS[0].label);
    }
}

void Menu::CloseButton(const ImVec2& pos, float size)
{
    ImGui::SetCursorScreenPos(pos);

    if (UI::Theme != UI::THEME_XP && UI::Theme != UI::THEME_CLASSIC)
    {
        if (UI::IconButton("##close_menu", ICON_CLOSE, size, "Close (Home)"))
            showMenu = false;
        return;
    }

    const bool clicked = ImGui::InvisibleButton("##close_menu", ImVec2(size, size));
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + size, pos.y + size);

    if (UI::Theme == UI::THEME_XP)
    {
        // Luna's red close button
        const float r = S(3.0f);
        UI::Gradient(draw, pos, max, hovered ? IM_COL32(255, 168, 140, 255) : IM_COL32(240, 144, 108, 255),
            held ? IM_COL32(170, 50, 20, 255) : IM_COL32(210, 66, 30, 255), r);
        draw->AddRect(pos, max, IM_COL32(255, 255, 255, 255), r);
        const float pad = size * 0.3f;
        draw->AddLine(ImVec2(pos.x + pad, pos.y + pad), ImVec2(max.x - pad, max.y - pad), IM_COL32(255, 255, 255, 255), std::max(1.5f, S(2.2f)));
        draw->AddLine(ImVec2(max.x - pad, pos.y + pad), ImVec2(pos.x + pad, max.y - pad), IM_COL32(255, 255, 255, 255), std::max(1.5f, S(2.2f)));
    }
    else
    {
        // VGUI's bevelled "x"
        draw->AddRectFilled(pos, max, hovered ? UI::Col::Raised : UI::Col::Background);
        UI::Bevel(draw, pos, max, !held);
        const ImVec2 textSize = UI::FontText->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, "x");
        draw->AddText(UI::FontText, ImGui::GetFontSize(), ImVec2(std::floor(pos.x + (size - textSize.x) * 0.5f) + (held ? 1.0f : 0.0f),
            std::floor(pos.y + (size - textSize.y) * 0.5f) - S(1.0f) + (held ? 1.0f : 0.0f)), UI::Col::Text, "x");
    }

    if (hovered)
        ImGui::SetTooltip("%s", tr("Close (Home)"));

    if (clicked)
        showMenu = false;
}

void Menu::RenderStatusAndClose(const ImVec2& origin, float width, float height)
{
    const StatusLine status = CurrentStatus();
    const bool retro = UI::Theme == UI::THEME_XP || UI::Theme == UI::THEME_CLASSIC;
    const float closeSize = retro ? std::min(S(22.0f), height - S(8.0f)) : std::min(S(34.0f), height - S(8.0f));
    const float statusWidth = ImGui::CalcTextSize(tr(status.text)).x + S(24.0f);
    ImGui::SetCursorScreenPos(ImVec2(origin.x + width - closeSize - S(14.0f) - statusWidth - S(12.0f), origin.y + (height - ImGui::GetTextLineHeight()) * 0.5f));
    UI::Status(status.ready, status.text, status.error.empty() ? nullptr : status.error.c_str());

    CloseButton(ImVec2(origin.x + width - closeSize - S(14.0f), std::floor(origin.y + (height - closeSize) * 0.5f)), closeSize);
}

float Menu::TopTabsWidth(float room, bool* iconsOnly)
{
    const float gap = UI::Theme == UI::THEME_XP || UI::Theme == UI::THEME_CLASSIC ? S(2.0f) : 0.0f;
    bool icons = Config::CurrentTheme().iconsOnly;
    const auto total = [&](bool only)
    {
        float width = 0.0f;
        for (const TabInfo& tab : MENU_TABS)
            width += UI::TopTabWidth(tab.label, only) + gap;
        return width;
    };

    float width = total(icons);

    if (!icons && width > room)   // the names don't fit: just the icons
    {
        icons = true;
        width = total(true);
    }

    if (iconsOnly)
        *iconsOnly = icons;

    return width;
}

void Menu::RenderTopTabs(float x, float y, float height, float right)
{
    bool iconsOnly = false;
    TopTabsWidth(right - x, &iconsOnly);
    const float gap = UI::Theme == UI::THEME_XP || UI::Theme == UI::THEME_CLASSIC ? S(2.0f) : 0.0f;
    ImGui::SetCursorScreenPos(ImVec2(x, y));

    for (const TabInfo& tab : MENU_TABS)
    {
        if (UI::TopTab(tab.label, tab.icon, activeTab == tab.id, height, iconsOnly))
            activeTab = tab.id;
        ImGui::SameLine(0.0f, gap);
    }
}

// Behind the pages (the window's own draw list is drawn under its child windows): the blurred game and the window's tint
// (a theme with blur), then the theme's northern lights, god rays and stars - under the top bar.
void Menu::RenderBackdrop(float headerHeight)
{
    const Config::theme_t& theme = Config::CurrentTheme();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    const float rounding = ImGui::GetStyle().WindowRounding;

    // glass: a soft shadow under the floating window (behind it, on the screen)
    if (UI::Theme == UI::THEME_GLASS)
    {
        ImDrawList* back = ImGui::GetBackgroundDrawList();
        for (int i = 1; i <= 6; ++i)
        {
            const float grow = S(4.0f) * i;
            back->AddRect(ImVec2(origin.x - grow, origin.y - grow + S(10.0f)), ImVec2(end.x + grow, end.y + grow + S(10.0f)),
                IM_COL32(0, 0, 0, 22 - i * 3), rounding + grow, 0, S(4.0f));
        }
    }

    if (UI::BlurBehind)
    {
        Backdrop::Draw(draw, origin, end, rounding);
        draw->AddRectFilled(origin, end, UI::Col::Background, rounding);
    }

    const ImVec2 backMin(origin.x + S(8.0f), origin.y + headerHeight);
    const ImVec2 backMax(end.x - S(8.0f), end.y - S(8.0f));

    if (theme.lights)
    {
        // the accent, and for the second curtain the accent's hue turned toward teal (lavender -> cyan, gold -> pink)
        const ImVec4 accent = ImGui::ColorConvertU32ToFloat4(UI::Col::Accent);
        float h = 0.0f, s = 0.0f, v = 0.0f, r = 0.0f, g = 0.0f, b = 0.0f;
        ImGui::ColorConvertRGBtoHSV(accent.x, accent.y, accent.z, h, s, v);
        ImGui::ColorConvertHSVtoRGB(std::fmod(h + 0.78f, 1.0f), std::max(s, 0.45f), std::max(v, 0.8f), r, g, b);
        UI::NorthernLights(draw, backMin, backMax, UI::Col::Accent, ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, 1.0f)));
    }

    if (theme.rays)
    {
        // the window's colour halfway to white
        const ImVec4 main = ImGui::ColorConvertU32ToFloat4(UI::Col::Background);
        UI::GodRays(draw, backMin, backMax, ImGui::ColorConvertFloat4ToU32(ImVec4(main.x + (1.0f - main.x) * 0.48f,
            main.y + (1.0f - main.y) * 0.48f, main.z + (1.0f - main.z) * 0.48f, 1.0f)));
    }

    if (theme.stars)
        UI::Stars(draw, backMin, backMax, static_cast<float>(theme.starDensity) / 100.0f, theme.starSpeed);
}

// Aurora: the top bar with the name spaced out over an accent line - in its middle, or at its left with the tabs after
// it - and the page's title ("FEATURES / Cases" over "Cases").
void Menu::RenderAuroraFrame(float headerHeight, float titleHeight, float pageLeft, bool tabsOnTop)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const float rounding = ImGui::GetStyle().WindowRounding;
    const float fontSize = ImGui::GetFontSize();

    // top bar
    draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + headerHeight), UI::Col::Header, rounding, ImDrawFlags_RoundCornersTop);
    draw->AddRectFilled(ImVec2(origin.x, origin.y + headerHeight - S(1.0f)), ImVec2(origin.x + size.x, origin.y + headerHeight),
        UI::WithAlpha(UI::Col::Accent, 0.82f));

    // the name: in the middle, or at the left with the tabs on top (a little smaller, to leave them room)
    const float brandSize = fontSize * (tabsOnTop ? 1.35f : 1.6f);
    const float spacing = tabsOnTop ? S(2.5f) : S(3.0f);
    const float brandWidth = UI::SpacedText(nullptr, UI::FontHeading, brandSize, ImVec2(0.0f, 0.0f), 0, "LOOTLINE", spacing);
    const float brandX = tabsOnTop ? origin.x + S(20.0f) : origin.x + (size.x - brandWidth) * 0.5f;
    const ImVec2 brandPos(std::floor(brandX), std::floor(origin.y + (headerHeight - brandSize) * 0.5f));
    UI::SpacedText(draw, UI::FontHeading, brandSize, ImVec2(brandPos.x, brandPos.y + S(1.0f)), UI::WithAlpha(UI::Col::Accent, 0.42f), "LOOTLINE", spacing);
    UI::SpacedText(draw, UI::FontHeading, brandSize, brandPos, UI::Col::Accent, "LOOTLINE", spacing);

    const float creditX = brandPos.x + brandWidth + S(12.0f);
    const float creditWidth = Brand::Draw(draw, creditX, brandPos.y + UI::FontHeading->GetFontBaked(brandSize)->Ascent, brandSize * 0.58f);

    if (tabsOnTop)
        RenderTopTabs(creditX + creditWidth + S(28.0f), origin.y, headerHeight - S(1.0f), origin.x + size.x - S(250.0f));

    RenderStatusAndClose(origin, size.x, headerHeight);

    // the page's title: where you are, then its name in the accent
    int current = 0;
    for (int i = 0; i < static_cast<int>(std::size(MENU_TABS)); ++i)
        if (MENU_TABS[i].id == activeTab)
            current = i;

    const std::string name = TabName(MENU_TABS[current].label);
    const std::string crumb = std::string(current < FEATURE_TABS ? tr("FEATURES") : tr("MORE")) + "  /  " + name;
    const float titleLeft = origin.x + pageLeft + S(16.0f);
    const float crumbSize = fontSize * 0.8f;
    const float headingSize = fontSize * 1.3f;
    const float titleTop = origin.y + headerHeight + (titleHeight - crumbSize - S(4.0f) - headingSize) * 0.5f + S(2.0f);
    draw->AddText(UI::FontSemibold, crumbSize, ImVec2(titleLeft, titleTop), UI::Col::TextDim, crumb.c_str());
    draw->AddText(UI::FontHeading, headingSize, ImVec2(titleLeft, titleTop + crumbSize + S(4.0f)), UI::Col::Accent, name.c_str());
}

// Windows XP (Luna): the blue title bar ("Lootline - Cases", the red close), the tabs on the beige, the white sheet the
// page is on, the status bar at the bottom, the window's blue frame.
void Menu::RenderXpFrame(float headerHeight, float footerHeight, float pageLeft, float pageRight, bool tabsOnTop)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    const float rounding = ImGui::GetStyle().WindowRounding;
    const float bar = S(32.0f);
    constexpr ImU32 WHITE = IM_COL32(255, 255, 255, 255);
    constexpr ImU32 BLACK = IM_COL32(0, 0, 0, 255);
    const auto mix = [](ImU32 a, ImU32 b, float t)
    {
        const ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
        return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t));
    };

    // the title bar: lighter at the top, a lit line under its edge
    UI::Gradient(draw, origin, ImVec2(end.x, origin.y + bar), mix(UI::Col::Accent, WHITE, 0.3f), mix(UI::Col::Accent, BLACK, 0.08f), rounding,
        ImDrawFlags_RoundCornersTop);
    draw->AddLine(ImVec2(origin.x + rounding, origin.y + 1.0f), ImVec2(end.x - rounding, origin.y + 1.0f), UI::WithAlpha(WHITE, 0.45f));

    // the window's icon, "Lootline - <page>", the credit
    const float logo = S(20.0f);
    UI::Logo(draw, ImVec2(origin.x + S(8.0f), std::floor(origin.y + (bar - logo) * 0.5f)), logo);
    const float titleSize = ImGui::GetFontSize() * 0.95f;
    const std::string title = "Lootline - " + CurrentTabName(activeTab);
    const ImVec2 titlePos(origin.x + S(8.0f) + logo + S(7.0f), std::floor(origin.y + (bar - titleSize) * 0.5f));
    draw->AddText(UI::FontSemibold, titleSize, ImVec2(titlePos.x + 1.0f, titlePos.y + 1.0f), mix(UI::Col::Accent, BLACK, 0.6f), title.c_str());
    draw->AddText(UI::FontSemibold, titleSize, titlePos, WHITE, title.c_str());
    const float titleWidth = UI::FontSemibold->CalcTextSizeA(titleSize, FLT_MAX, 0.0f, title.c_str()).x;
    // the credit in light colours on the blue (its usual dim text and accent would sink into it)
    const ImU32 dim = UI::Col::TextDim, accent = UI::Col::Accent;
    UI::Col::TextDim = IM_COL32(214, 228, 255, 255);
    UI::Col::Accent = IM_COL32(255, 214, 102, 255);
    Brand::Draw(draw, titlePos.x + titleWidth + S(10.0f), titlePos.y + UI::FontSemibold->GetFontBaked(titleSize)->Ascent, titleSize * 0.72f);
    UI::Col::TextDim = dim;
    UI::Col::Accent = accent;

    const float closeSize = S(22.0f);
    CloseButton(ImVec2(end.x - closeSize - S(6.0f), std::floor(origin.y + (bar - closeSize) * 0.5f)), closeSize);

    // the white sheet (first: the picked tab joins it)
    const ImVec2 sheetMin(origin.x + pageLeft + S(8.0f), origin.y + headerHeight);
    const ImVec2 sheetMax(end.x - pageRight - S(8.0f), end.y - footerHeight - S(4.0f));
    draw->AddRectFilled(sheetMin, sheetMax, UI::Col::Panel);
    draw->AddRect(sheetMin, sheetMax, UI::Col::Border);

    if (tabsOnTop)
        RenderTopTabs(origin.x + S(12.0f), origin.y + bar + S(8.0f), S(28.0f), end.x - S(12.0f));

    // the status bar: what's working | the page | Lootline
    const StatusLine status = CurrentStatus();
    const float statusTop = end.y - footerHeight;
    draw->AddLine(ImVec2(origin.x + S(3.0f), statusTop), ImVec2(end.x - S(3.0f), statusTop), UI::Col::Border);
    const float lineY = std::floor(statusTop + (footerHeight - ImGui::GetFontSize() * 0.9f) * 0.5f);
    const float dotX = origin.x + S(14.0f);
    draw->AddCircleFilled(ImVec2(dotX, statusTop + footerHeight * 0.5f), S(4.0f), status.ready ? IM_COL32(33, 161, 33, 255) : UI::Col::Warning);
    const std::string statusText = tr(status.text);
    draw->AddText(UI::FontText, ImGui::GetFontSize() * 0.9f, ImVec2(dotX + S(10.0f), lineY), UI::Col::Text, statusText.c_str());
    const float statusEnd = dotX + S(10.0f) + UI::FontText->CalcTextSizeA(ImGui::GetFontSize() * 0.9f, FLT_MAX, 0.0f, statusText.c_str()).x + S(12.0f);
    draw->AddLine(ImVec2(statusEnd, statusTop + S(4.0f)), ImVec2(statusEnd, end.y - S(4.0f)), UI::Col::Shadow);
    const std::string page = CurrentTabName(activeTab);
    draw->AddText(UI::FontText, ImGui::GetFontSize() * 0.9f, ImVec2(statusEnd + S(10.0f), lineY), UI::Col::Text, page.c_str());
    const float nameWidth = UI::FontText->CalcTextSizeA(ImGui::GetFontSize() * 0.9f, FLT_MAX, 0.0f, "Lootline").x;
    draw->AddLine(ImVec2(end.x - nameWidth - S(24.0f), statusTop + S(4.0f)), ImVec2(end.x - nameWidth - S(24.0f), end.y - S(4.0f)), UI::Col::Shadow);
    draw->AddText(UI::FontText, ImGui::GetFontSize() * 0.9f, ImVec2(end.x - nameWidth - S(12.0f), lineY), UI::Col::Text, "Lootline");

    if (!status.ready && !status.error.empty() && ImGui::IsMouseHoveringRect(ImVec2(origin.x, statusTop), ImVec2(statusEnd, end.y)))
        ImGui::SetTooltip("%s", status.error.c_str());

    // the blue frame round it all
    draw->AddRect(origin, end, mix(UI::Col::Accent, BLACK, 0.2f), rounding, 0, S(3.0f));
}

// CS 1.6 / old Steam: "L O O T L I N E" and the credit, what's working, the bevelled "x"; VGUI tabs; the frame round the
// page (raised, joined to the picked tab); the window's own bevel.
void Menu::RenderClassicFrame(float headerHeight, float pageLeft, float pageRight, bool tabsOnTop)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    const float bar = S(36.0f);

    const float nameSize = ImGui::GetFontSize() * 0.95f;
    const ImVec2 namePos(origin.x + S(14.0f), std::floor(origin.y + (bar - nameSize) * 0.5f));
    const float nameWidth = UI::SpacedText(draw, UI::FontSemibold, nameSize, namePos, UI::Col::Text, "LOOTLINE", S(3.0f));
    Brand::Draw(draw, namePos.x + nameWidth + S(12.0f), namePos.y + UI::FontSemibold->GetFontBaked(nameSize)->Ascent, nameSize * 0.78f);
    RenderStatusAndClose(origin, size.x, bar);

    // the frame round the page, then the tabs on it
    const ImVec2 frameMin(origin.x + pageLeft + S(8.0f), origin.y + headerHeight);
    const ImVec2 frameMax(end.x - pageRight - S(8.0f), end.y - S(8.0f));
    UI::Bevel(draw, frameMin, frameMax, true);

    if (tabsOnTop)
        RenderTopTabs(origin.x + S(10.0f), origin.y + bar, S(30.0f), end.x - S(10.0f));

    UI::Bevel(draw, origin, end, true);
}

// Frosted glass: "L O O T L I N E", the tabs as pills in a glass bar, what's working, close; the window's lit edge.
void Menu::RenderGlassFrame(float headerHeight, bool tabsOnTop)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    const float rounding = ImGui::GetStyle().WindowRounding;
    const float fontSize = ImGui::GetFontSize();

    const float brandSize = fontSize * 1.15f;
    const ImVec2 brandPos(origin.x + S(24.0f), std::floor(origin.y + (headerHeight - brandSize) * 0.5f));
    const float brandWidth = UI::SpacedText(draw, UI::FontHeading, brandSize, brandPos, UI::Col::Text, "LOOTLINE", S(4.0f));
    const float creditX = brandPos.x + brandWidth + S(10.0f);
    const float creditWidth = Brand::Draw(draw, creditX, brandPos.y + UI::FontHeading->GetFontBaked(brandSize)->Ascent, brandSize * 0.6f);

    if (tabsOnTop)
    {
        const float x = creditX + creditWidth + S(24.0f);
        const float right = end.x - S(250.0f);
        const float width = TopTabsWidth(right - x, nullptr);
        const ImVec2 pillMin(x - S(4.0f), origin.y + S(9.0f));
        const ImVec2 pillMax(x + width + S(4.0f), origin.y + headerHeight - S(9.0f));
        const float r = (pillMax.y - pillMin.y) * 0.5f;
        draw->AddRectFilled(pillMin, pillMax, UI::Col::Panel, r);
        draw->AddRect(pillMin, pillMax, UI::Col::Border, r);
        RenderTopTabs(x, pillMin.y + S(1.0f), pillMax.y - pillMin.y - S(2.0f), right);
    }

    RenderStatusAndClose(origin, size.x, headerHeight);
    draw->AddLine(ImVec2(origin.x + S(18.0f), origin.y + headerHeight - 1.0f), ImVec2(end.x - S(18.0f), origin.y + headerHeight - 1.0f), UI::Col::Border);

    // the glass's edge: a thin bright border, brighter along the top
    draw->AddRect(origin, end, UI::WithAlpha(UI::Col::Text, 0.32f), rounding);
    draw->AddLine(ImVec2(origin.x + rounding, origin.y + 1.0f), ImVec2(end.x - rounding, origin.y + 1.0f), UI::Col::Light);
}

// The side bar: "FEATURES" (the item tabs) and "MORE" (the rest) - or, icons only, the tiles with a line between the two
// groups. Lootline's has the header's colour with a line on the page's side; XP's is an Explorer task pane (blue); CS 1.6's
// a bevelled column; glass's and Aurora's float over the window.
void Menu::RenderSideTabs(float left, float top, float width, float bottomGap)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const bool onLeft = left < origin.x + size.x * 0.5f;
    const bool iconsOnly = Config::CurrentTheme().iconsOnly;
    const float bottom = origin.y + size.y - bottomGap;
    ImU32 groupColor = UI::Col::TextFaint;

    switch (UI::Theme)
    {
    case UI::THEME_AURORA:
        groupColor = UI::WithAlpha(UI::Col::Accent, 0.88f);
        break;
    case UI::THEME_XP:
    {
        const ImVec2 paneMin(left + (onLeft ? S(8.0f) : S(4.0f)), top);
        const ImVec2 paneMax(left + width - (onLeft ? S(4.0f) : S(8.0f)), bottom - S(4.0f));
        const ImVec4 a = ImGui::ColorConvertU32ToFloat4(UI::Col::Accent);
        const auto toward = [&](float t) { return ImGui::ColorConvertFloat4ToU32(ImVec4(a.x + (1.0f - a.x) * t, a.y + (1.0f - a.y) * t, a.z + (1.0f - a.z) * t, 1.0f)); };
        UI::Gradient(draw, paneMin, paneMax, toward(0.42f), toward(0.12f), S(3.0f));
        groupColor = IM_COL32(255, 255, 255, 255);
        break;
    }
    case UI::THEME_CLASSIC:
    {
        const ImVec2 paneMin(left + (onLeft ? S(8.0f) : S(2.0f)), top);
        const ImVec2 paneMax(left + width - (onLeft ? S(2.0f) : S(8.0f)), bottom - S(8.0f));
        draw->AddRectFilled(paneMin, paneMax, UI::Col::Panel);
        UI::Bevel(draw, paneMin, paneMax, false);
        groupColor = UI::Col::Accent;
        break;
    }
    case UI::THEME_GLASS:
    {
        const ImVec2 paneMin(left + (onLeft ? S(10.0f) : S(4.0f)), top + S(6.0f));
        const ImVec2 paneMax(left + width - (onLeft ? S(4.0f) : S(10.0f)), bottom - S(10.0f));
        draw->AddRectFilled(paneMin, paneMax, UI::Col::Panel, UI::Round(12.0f));
        draw->AddRect(paneMin, paneMax, UI::Col::Border, UI::Round(12.0f));
        groupColor = UI::Col::TextDim;
        break;
    }
    default:
    {
        draw->AddRectFilled(ImVec2(left, top), ImVec2(left + width, bottom), UI::Col::Header, ImGui::GetStyle().WindowRounding,
            onLeft ? ImDrawFlags_RoundCornersBottomLeft : ImDrawFlags_RoundCornersBottomRight);
        const float lineX = onLeft ? left + width - 1.0f : left;
        draw->AddLine(ImVec2(lineX, top), ImVec2(lineX, bottom), UI::Col::Border);
        break;
    }
    }

    const float groupSize = ImGui::GetFontSize() * 0.78f;
    const float pad = S(12.0f) + (UI::Theme >= UI::THEME_XP ? S(4.0f) : 0.0f);
    const float tabWidth = width - pad * 2.0f;
    const float tabHeight = iconsOnly ? tabWidth : S(UI::Theme == UI::THEME_XP || UI::Theme == UI::THEME_CLASSIC ? 38.0f : 46.0f);
    float y = top + S(20.0f);

    for (int group = 0; group < 2; ++group)
    {
        if (!iconsOnly)
        {
            UI::SpacedText(draw, UI::FontSemibold, groupSize, ImVec2(left + pad + S(4.0f), y), groupColor,
                group == 0 ? tr("FEATURES") : tr("MORE"), S(2.5f));
            y += groupSize + S(12.0f);
        }
        else if (group == 1)
        {
            draw->AddLine(ImVec2(left + pad + S(6.0f), y), ImVec2(left + width - pad - S(6.0f), y), UI::WithAlpha(groupColor, 0.5f));
            y += S(14.0f);
        }

        const int first = group == 0 ? 0 : FEATURE_TABS;
        const int last = group == 0 ? FEATURE_TABS : static_cast<int>(std::size(MENU_TABS));

        for (int i = first; i < last; ++i)
        {
            ImGui::SetCursorScreenPos(ImVec2(left + pad, y));
            if (UI::SideTab(MENU_TABS[i].label, MENU_TABS[i].icon, activeTab == MENU_TABS[i].id, tabWidth, tabHeight, iconsOnly))
                activeTab = MENU_TABS[i].id;
            y += tabHeight + S(UI::Theme == UI::THEME_XP || UI::Theme == UI::THEME_CLASSIC ? 4.0f : 8.0f);
        }

        y += iconsOnly ? S(6.0f) : S(18.0f);
    }
}

// Logo, name, the tabs (when they're on top), what's working, close.
void Menu::RenderHeader(float height, bool tabs)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const float width = ImGui::GetWindowWidth();
    const float rounding = ImGui::GetStyle().WindowRounding;

    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height), UI::Col::Header, rounding, ImDrawFlags_RoundCornersTop);
    draw->AddLine(ImVec2(origin.x, origin.y + height - 1.0f), ImVec2(origin.x + width, origin.y + height - 1.0f), UI::Col::Border);

    // logo + wordmark
    const float logoSize = S(32.0f);
    const ImVec2 logoPos(origin.x + S(18.0f), origin.y + (height - logoSize) * 0.5f);
    UI::Logo(draw, logoPos, logoSize);

    const float nameSize = ImGui::GetFontSize() * 1.35f;
    const ImVec2 namePos(logoPos.x + logoSize + S(12.0f), origin.y + height * 0.5f - nameSize * 0.62f);
    draw->AddText(UI::FontHeading, nameSize, namePos, UI::Col::Text, "LOOTLINE");
    const float nameWidth = UI::FontHeading->CalcTextSizeA(nameSize, FLT_MAX, 0.0f, "LOOTLINE").x;
    const float creditX = namePos.x + nameWidth + S(10.0f);
    const float creditWidth = Brand::Draw(draw, creditX, namePos.y + UI::FontHeading->GetFontBaked(nameSize)->Ascent, nameSize * 0.64f);
    draw->AddText(UI::FontText, ImGui::GetFontSize() * 0.72f, ImVec2(namePos.x + S(1.0f), namePos.y + nameSize * 1.02f), UI::Col::TextFaint, tr("inventory & cases"));

    // tabs
    if (tabs)
        RenderTopTabs(creditX + creditWidth + S(34.0f), origin.y, height, origin.x + width - S(250.0f));

    // right side: status + close
    RenderStatusAndClose(origin, width, height);
}

void Menu::toggleMenu()
{
    showMenu = !showMenu;
    centerCursorPending = showMenu;
}

// ── the start-up screen ──

namespace
{
    // initGame's steps: about how long each one takes (ms, from the "start-up" line in the log), so the line keeps an even
    // pace instead of jumping through the quick ones and stalling on the long ones
    constexpr float LOAD_STEP_MS[] = { 200.0f, 20.0f, 10.0f, 300.0f, 900.0f, 2100.0f, 60.0f, 1500.0f };

    struct LoadingState
    {
        bool started = false;       // a loading frame was drawn
        double startedAt = 0.0;     // ImGui::GetTime() of it
        int step = -1;
        double stepAt = 0.0;        // this step began
        float shown = 0.0f;         // the line's fill now (it glides to where it should be)
        std::string text;           // the line under it, and the one before (cross-faded)
        std::string oldText;
        double textAt = -10.0;
        float note = 0.0f;          // the "CS2 may freeze" line, 0..1 (it eases in and out)
        bool ready = false;         // the ready hint began
        double readyAt = 0.0;
        bool closing = false;       // the menu was opened: it goes
        double closeAt = 0.0;
        bool gone = false;          // the ready hint is over (once per inject)
    };

    LoadingState g_loading;

    ImU32 LoadingColour(int r, int g, int b, float alpha)
    {
        return IM_COL32(r, g, b, static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f));
    }

    float EaseOut(float t)
    {
        t = std::clamp(t, 0.0f, 1.0f);
        return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    }

    // `value` towards `target`, smoothly whatever the frame rate
    void Glide(float& value, float target, float dt, float speed)
    {
        value += (target - value) * (1.0f - std::exp(-dt * speed));
    }

    void SetLoadingText(const std::string& text, double now)
    {
        if (text == g_loading.text)
            return;

        g_loading.oldText = g_loading.text;
        g_loading.text = text;
        g_loading.textAt = now;
    }

    // The card in the middle of the screen: the mark, LOOTLINE, the line at `fill`, the step under it (cross-faded), the
    // "CS2 may freeze" note under that. Its own colours and scale (the screen's height): the theme and the menu's scale
    // aren't set up while loading. alpha: the whole card; dim: the game behind it, darker.
    void DrawLoadingCard(float fill, float alpha, float dim, bool done)
    {
        if (alpha <= 0.0f || !UI::FontHeading || !UI::FontText)
            return;

        ImDrawList* draw = ImGui::GetForegroundDrawList();
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        const float k = std::clamp(display.y / 1080.0f, 0.75f, 2.0f);
        const double now = ImGui::GetTime();

        if (dim > 0.0f)
            draw->AddRectFilled(ImVec2(0.0f, 0.0f), display, LoadingColour(0, 0, 0, 0.35f * dim));

        static const char* const NOTE = "CS2 may freeze for a moment here - it hasn't crashed.";
        const char* note = tr(NOTE);
        const float textSize = std::floor(15.0f * k);
        const float noteSize = std::floor(13.0f * k);
        const float textWidth = std::max(UI::FontText->CalcTextSizeA(textSize, FLT_MAX, 0.0f, g_loading.text.c_str()).x,
            UI::FontText->CalcTextSizeA(textSize, FLT_MAX, 0.0f, g_loading.oldText.c_str()).x);
        const float noteWidth = UI::FontText->CalcTextSizeA(noteSize, FLT_MAX, 0.0f, note).x;
        const float noteAmount = EaseOut(g_loading.note);

        // the card: it rises a few pixels as it fades in; it grows down when the note shows
        const float rise = (1.0f - alpha) * 10.0f * k;
        const float baseHeight = 190.0f * k;
        const float plateWidth = std::floor(std::max({ 340.0f * k, textWidth + 72.0f * k, noteWidth * noteAmount + 72.0f * k }));
        const float plateHeight = std::floor(baseHeight + 26.0f * k * noteAmount);
        const float centreX = std::floor(display.x * 0.5f);
        const ImVec2 plateMin(std::floor(centreX - plateWidth * 0.5f), std::floor(display.y * 0.5f - baseHeight * 0.5f + rise));
        const ImVec2 plateMax(plateMin.x + plateWidth, plateMin.y + plateHeight);
        const float rounding = 16.0f * k;

        // a soft shadow (thin layers), the plate, a faint edge
        for (int layer = 1; layer <= 6; ++layer)
        {
            const float grow = static_cast<float>(layer) * 3.0f * k;
            draw->AddRectFilled(ImVec2(plateMin.x - grow, plateMin.y - grow + 5.0f * k), ImVec2(plateMax.x + grow, plateMax.y + grow + 5.0f * k),
                LoadingColour(0, 0, 0, 0.05f * alpha), rounding + grow);
        }

        draw->AddRectFilled(plateMin, plateMax, LoadingColour(16, 17, 23, 0.93f * alpha), rounding);
        draw->AddRect(plateMin, plateMax, LoadingColour(255, 255, 255, 0.07f * alpha), rounding, 0, 1.0f);

        // the mark: a gold case (a lighter lid, its line and latch), a slow glow breathing behind it while it loads
        const float mark = std::floor(34.0f * k);
        float y = plateMin.y + std::floor(28.0f * k);
        const ImVec2 markMin(std::floor(centreX - mark * 0.5f), y);
        const ImVec2 markMax(markMin.x + mark, markMin.y + mark);
        const float breathe = done ? 1.0f : 0.5f + 0.5f * std::sin(static_cast<float>(now) * 2.4f);

        for (int layer = 1; layer <= 5; ++layer)
        {
            const float grow = static_cast<float>(layer) * 3.0f * k;
            draw->AddRectFilled(ImVec2(markMin.x - grow, markMin.y - grow), ImVec2(markMax.x + grow, markMax.y + grow),
                LoadingColour(232, 177, 58, (0.025f + 0.035f * breathe) * alpha), 9.0f * k + grow);
        }

        const ImU32 gold = LoadingColour(232, 177, 58, alpha);
        const ImU32 cut = LoadingColour(16, 17, 23, 0.6f * alpha);
        const float lid = std::floor(mark * 0.38f);
        draw->AddRectFilled(markMin, markMax, gold, 9.0f * k);
        draw->AddRectFilled(markMin, ImVec2(markMax.x, markMin.y + lid), LoadingColour(248, 204, 104, alpha), 9.0f * k, ImDrawFlags_RoundCornersTop);
        draw->AddRectFilled(ImVec2(markMin.x, markMin.y + lid), ImVec2(markMax.x, markMin.y + lid + std::max(1.0f, std::floor(2.0f * k))), cut);
        draw->AddRectFilled(ImVec2(centreX - 3.0f * k, markMin.y + mark * 0.28f), ImVec2(centreX + 3.0f * k, markMin.y + mark * 0.56f), cut, 1.5f * k);
        y = markMax.y + std::floor(18.0f * k);

        // LOOTLINE, its letters spaced
        const float nameSize = std::floor(24.0f * k);
        const float spacing = 7.0f * k;
        const float nameWidth = UI::SpacedText(nullptr, UI::FontHeading, nameSize, ImVec2(0.0f, 0.0f), 0, "LOOTLINE", spacing);
        UI::SpacedText(draw, UI::FontHeading, nameSize, ImVec2(std::floor(centreX - nameWidth * 0.5f), y), LoadingColour(240, 238, 244, alpha),
            "LOOTLINE", spacing);
        y += nameSize + std::floor(20.0f * k);

        // the line: its gold with a soft bright head, and a glint running along it while it loads
        const float lineWidth = std::floor(220.0f * k);
        const float lineHeight = std::max(3.0f, std::floor(3.0f * k));
        const ImVec2 lineMin(std::floor(centreX - lineWidth * 0.5f), std::floor(y));
        const ImVec2 lineMax(lineMin.x + lineWidth, lineMin.y + lineHeight);
        draw->AddRectFilled(lineMin, lineMax, LoadingColour(255, 255, 255, 0.08f * alpha), lineHeight);

        const float fillX = lineMin.x + lineWidth * std::clamp(fill, 0.0f, 1.0f);

        if (fillX > lineMin.x + 1.0f)
        {
            draw->AddRectFilled(lineMin, ImVec2(fillX, lineMax.y), gold, lineHeight);

            if (!done)
                for (int layer = 1; layer <= 3; ++layer)
                    draw->AddCircleFilled(ImVec2(fillX, lineMin.y + lineHeight * 0.5f), lineHeight * (0.6f + 0.7f * static_cast<float>(layer)),
                        LoadingColour(255, 224, 150, 0.12f * alpha), 16);
        }

        if (!done && fillX > lineMin.x + 16.0f * k)
        {
            const float band = 18.0f * k;
            const float at = lineMin.x + std::fmod(static_cast<float>(now) * 0.7f, 1.0f) * (fillX - lineMin.x + band);
            const ImU32 clear = LoadingColour(255, 244, 214, 0.0f);
            const ImU32 bright = LoadingColour(255, 244, 214, 0.8f * alpha);
            draw->PushClipRect(lineMin, ImVec2(fillX, lineMax.y), true);
            draw->AddRectFilledMultiColor(ImVec2(at - band, lineMin.y), ImVec2(at, lineMax.y), clear, bright, bright, clear);
            draw->AddRectFilledMultiColor(ImVec2(at, lineMin.y), ImVec2(at + band, lineMax.y), bright, clear, clear, bright);
            draw->PopClipRect();
        }

        y = lineMax.y + std::floor(15.0f * k);

        // the step, cross-faded when it changes ("Press Home to open" brighter)
        const float fade = std::clamp(static_cast<float>(now - g_loading.textAt) / 0.3f, 0.0f, 1.0f);
        const auto drawText = [&](const std::string& text, float amount, bool bright)
        {
            if (amount <= 0.0f || text.empty())
                return;

            const float width = UI::FontText->CalcTextSizeA(textSize, FLT_MAX, 0.0f, text.c_str()).x;
            draw->AddText(UI::FontText, textSize, ImVec2(std::floor(centreX - width * 0.5f), y),
                bright ? LoadingColour(240, 238, 244, amount * alpha) : LoadingColour(150, 156, 172, amount * alpha), text.c_str());
        };

        drawText(g_loading.oldText, 1.0f - fade, false);
        drawText(g_loading.text, fade, done);
        y += textSize + std::floor(11.0f * k);

        // the note: putting the hooks in stops the game for a moment - this frame stays on screen meanwhile
        if (noteAmount > 0.01f)
            draw->AddText(UI::FontText, noteSize, ImVec2(std::floor(centreX - noteWidth * 0.5f), y),
                LoadingColour(232, 177, 58, 0.9f * noteAmount * alpha), note);
    }
}

void LoadingScreen::Render(int step, int steps, const char* stepName)
{
    const double now = ImGui::GetTime();
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);

    if (!g_loading.started)
    {
        g_loading.started = true;
        g_loading.startedAt = now;
    }

    if (g_loading.step != step)
    {
        g_loading.step = step;
        g_loading.stepAt = now;
    }

    // where the line should be: the steps done (by how long each takes), and most of this one by now - never all of it
    float total = 0.0f;
    float done = 0.0f;

    for (int i = 0; i < steps; ++i)
    {
        const float ms = i < static_cast<int>(std::size(LOAD_STEP_MS)) ? LOAD_STEP_MS[i] : 500.0f;
        total += ms;

        if (i < step)
            done += ms;
        else if (i == step)
            done += ms * 0.92f * (1.0f - std::exp(-static_cast<float>(now - g_loading.stepAt) * 1000.0f / ms));
    }

    const float target = total > 0.0f ? std::min(done / total, 1.0f) : 0.0f;
    const float before = g_loading.shown;
    Glide(g_loading.shown, target, dt, 4.0f);
    g_loading.shown = std::max(g_loading.shown, before);   // never back

    SetLoadingText(std::string(tr(stepName ? stepName : "Loading")) + "...", now);

    // the last steps put the hooks in: CS2 may stop for a moment
    Glide(g_loading.note, step >= steps - 2 && step < steps ? 1.0f : 0.0f, dt, 8.0f);

    const float alpha = EaseOut(static_cast<float>(now - g_loading.startedAt) / 0.45f);
    DrawLoadingCard(g_loading.shown, alpha, alpha, false);
}

void LoadingScreen::ReadyHint(bool menuOpen)
{
    if (g_loading.gone)
        return;

    const double now = ImGui::GetTime();
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);

    if (!g_loading.ready)
    {
        g_loading.ready = true;
        g_loading.readyAt = now;
    }

    if (menuOpen && !g_loading.closing)
    {
        g_loading.closing = true;
        g_loading.closeAt = now;
    }

    // the line fills the rest, the note goes; the card stays 8 s (then fades), or goes quickly once you open the menu
    Glide(g_loading.shown, 1.0f, dt, 8.0f);
    Glide(g_loading.note, 0.0f, dt, 8.0f);

    const float age = static_cast<float>(now - g_loading.readyAt);
    float alpha = 1.0f;

    if (g_loading.closing)
        alpha = 1.0f - static_cast<float>(now - g_loading.closeAt) / 0.3f;
    else if (age > 8.0f)
        alpha = 1.0f - (age - 8.0f) / 0.6f;

    if (!g_loading.started)   // it was ready on the first frame: fade in
        alpha = std::min(alpha, EaseOut(age / 0.45f));

    if (alpha <= 0.0f)
    {
        g_loading.gone = true;
        return;
    }

    char text[160];
    snprintf(text, sizeof(text), tr("Press %s to open"), MenuState::KeyName(Config::menu.menuKey));
    SetLoadingText(text, now);

    // the game behind: back to its own brightness as soon as it's ready
    const float dim = g_loading.started ? std::max(0.0f, 1.0f - age / 0.5f) : 0.0f;
    DrawLoadingCard(g_loading.shown, EaseOut(alpha), dim * alpha, true);
}
