#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Leem: Lootline's own store window. "Buy with Lootline" on, CS2's store purchase opens this page instead of Steam's -
// served by Lootline itself on 127.0.0.1 (this PC only: Lootline never goes online), shown in the Steam overlay (or your
// browser). Nothing is paid and nothing is sent anywhere: "Purchase" makes the items in your inventory locally.
namespace Leem
{
    struct Line
    {
        std::string name;                   // CS2's own name for it ("Kilowatt Case Key")
        std::string price;                  // the store's price for the line, as CS2 writes it ("₪8.99")
        std::string rarity;                 // its rarity colour ("#b0c3d9"), "" = none
        int count = 1;
        std::vector<std::uint8_t> image;    // its picture (a PNG / JPEG from the game's files), empty = none
        std::string refused;                // "" = Leem sells it; else why not (a pass, Prime...)
    };

    struct Order
    {
        std::string token;                  // unguessable: the page's address
        std::vector<Line> lines;
        std::string total;                  // the store's total, as CS2 writes it
        bool russian = false;
    };

    // Main thread. The order on its page; the server starts the first time (127.0.0.1, a free port). Returns the page's
    // address ("" = the server couldn't start).
    std::string Show(Order order);
    // Main thread, every tick: an order the page finished - confirmed (Purchase) or cancelled. False = none.
    bool TakeResult(std::string& token, bool& confirmed);
    // The order's page says it's done (the items are made): "done" or "failed" + why.
    void Finish(const std::string& token, bool ok, const std::string& message);
    // Opens `url` in the Steam overlay (a modal window, like a real purchase), else in your browser. Main thread.
    void Open(const std::string& url);
    // The page's header buttons (any thread reads them once): "Inventory" (main thread: CS2's inventory tab), "Lootline"
    // (the menu opens it).
    [[nodiscard]] bool TakeGotoInventory();
    [[nodiscard]] bool TakeOpenMenu();

    // ── Explore more: random things to buy, a batch at a time ──
    // The page asks for a batch of a category ("random", "skins", "gold", "cases", "stickers", "charms"); the main thread
    // rolls it (Unboxer: names, prices from Lootline's list, pictures from the game's files) and hands it back. Buying
    // picks of it: the main thread makes them and says how it went.
    struct Offer
    {
        std::string name;                   // "StatTrak™ AK-47 | Redline (Field-Tested)"
        std::string sub;                    // "Field-Tested · 0.2314", "Container", "Sticker"...
        std::string price;                  // as the price list's currency writes it, "" = not listed
        double value = 0.0;                 // that price as a number (the shown currency): the cart's total
        std::string rarity;                 // "#eb4b4b"
        std::string kind;                   // the category it came from ("skins", "gold", ...)
        std::vector<std::uint8_t> image;    // its picture (PNG / JPEG), empty = none
        double dollars = 0.0;               // its price in USD (the wallet's money), 0 = not listed
        std::uint64_t itemId = 0;           // Market -> Sell ("mine"): which of your Lootline items it is
        // the item page's listings (a skin): its float, pattern, StatTrak / Souvenir, which wear tab, who sells it
        float wear = -1.0f;
        int seed = -1;
        bool statTrak = false;
        bool souvenir = false;
        int tier = -1;
        std::string seller;
        std::vector<int> stickers;          // its stickers (sticker kit ids) and charm (keychain id): their pictures are extras "s<id>" / "c<id>"
        std::vector<std::string> stickerNames;
        int charm = 0;
        std::string charmName;
        int quantity = -1;                  // the market search's rows: how many are listed
    };
    // a list's extra pictures (stickers / charms on the item page's listings), by key ("s123", "c45"); empty = none
    void SetExtraImage(const std::string& token, int batch, const std::string& key, std::vector<std::uint8_t> image);
    // The item page (explore category "item:<batch>:<index>"): its wear tabs and prices, as JSON - set before its batch.
    void SetItemInfo(const std::string& token, int batch, std::string json);
    // more = the page scrolled to its end: more of the same batch's category, added to it (the picks' numbers stay)
    bool TakeExploreRequest(std::string& token, std::string& category, int& batch, bool& more);
    void SetExplore(const std::string& token, int batch, std::vector<Offer> offers, bool more);
    // A batch's pictures come one by one after it (a few each frame: making them is the slow part); empty = it has none.
    void SetExploreImage(const std::string& token, int batch, int index, std::vector<std::uint8_t> image);
    // The page's cart bought: (batch, index) of each thing, from whichever list it was picked in.
    bool TakeExplorePurchase(std::string& token, std::vector<std::pair<int, int>>& picks);
    void FinishExplore(const std::string& token, bool ok, const std::string& message);
    // Unloading: the server stops.
    void Stop();
}
