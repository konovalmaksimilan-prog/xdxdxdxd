#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../../../../external/json/json.hpp"

// The Lootline Wallet: a balance in US dollars (shown in the currency picked in Settings -> Prices) that cases, keys and
// Leem's store cost, that selling your Lootline items on Leem's Market pays into, and that Leem's games bet. Nothing real:
// it lives in %USERPROFILE%\.lootline\wallet.json. Free mode (off) = everything free, as before. Any thread (one mutex).
namespace Wallet
{
    inline constexpr double START_BALANCE = 50.0;
    inline constexpr double QUICK_SELL = 0.85;   // "Sell now": the market price less 15%
    // a listing that sells: like Steam's market, the buyer pays 15% on top of what you receive (Leem 5% + Lootline 10%)
    inline constexpr double MARKET_FEE = 1.0 - 1.0 / 1.15;

    void Load();                                 // Unboxer::Initialize
    [[nodiscard]] bool On();                     // false = free mode
    void SetOn(bool on);
    [[nodiscard]] double Balance();
    [[nodiscard]] bool CanAfford(double dollars);   // free mode: always
    // Takes `dollars` (free mode: nothing, true). false = not enough - nothing taken. `what` goes in the history.
    bool Spend(double dollars, const std::string& what);
    void Add(double dollars, const std::string& what);

    // ── the daily bonus: $5, a dollar more each day in a row (up to $15); a missed day starts again ──
    struct Bonus
    {
        bool ready = false;
        double amount = 0.0;
        int streak = 0;                          // days in a row so far
    };
    [[nodiscard]] Bonus BonusState();
    double ClaimBonus();                         // what was paid, 0 = not ready

    // the page's view: balance, mode, bonus, history (newest first), the games' stats
    [[nodiscard]] nlohmann::json Json();

    // ── Leem's games (the page's thread). Each answers {"ok":false,"error":...} or its result with the new balance. ──
    nlohmann::json Coinflip(double bet, int side);                  // side 0 T, 1 CT: pays 1.95x
    nlohmann::json CrashStart(double bet);                          // the round's crash point is in the answer (the page plays it)
    nlohmann::json CrashCashOut(int round, double multiplier);
    nlohmann::json MinesStart(double bet, int mines);               // 5 x 5, 1..24 mines
    nlohmann::json MinesOpen(int round, int cell);
    nlohmann::json MinesCashOut(int round);

    // ── the Market's listings: your Lootline item up for sale at your price; bot buyers come (Tick) ──
    struct Listing
    {
        int id = 0;
        std::uint64_t itemId = 0;
        std::string name;
        std::string rarity;                      // the card's colour
        double ask = 0.0;                        // your price (USD)
        double market = 0.0;                     // its market price when listed
        std::uint64_t listedAt = 0;              // unix seconds
        double offer = 0.0;                      // a bot's counter-offer, 0 = none
        std::string offerBy;
        std::string state = "listed";            // listed, sold, cancelled, gone (the item isn't there any more)
        std::string buyer;
        double paid = 0.0;
    };
    // a new listing; false = that item is listed already
    bool List(std::uint64_t itemId, const std::string& name, const std::string& rarity, double ask, double market);
    bool CancelListing(int id);
    bool DeclineOffer(int id);
    // Main thread, about once a second: bot buyers. `exists`: the item is still yours. Each sale (or accepted offer) is
    // handed back to be taken out of the inventory - the wallet is paid here.
    struct Sale
    {
        std::uint64_t itemId = 0;
        std::string name;
        double paid = 0.0;
        std::string buyer;
    };
    std::vector<Sale> Tick(bool (*exists)(std::uint64_t itemId));
    bool AcceptOffer(int id, Sale& sale);        // the page's Accept: the sale (paid now), false = no offer
    [[nodiscard]] nlohmann::json ListingsJson();
    [[nodiscard]] bool Listed(std::uint64_t itemId);

    // ── buy orders (Leem's item page): your price for a skin; the money is held, a bot seller fills it now and then
    //    (sooner the closer to the market price, never under 70% of it) ──
    struct BuyOrder
    {
        int id = 0;
        std::string name;                        // "StatTrak™ AK-47 | Redline (Field-Tested)"
        std::string rarity;                      // the row's colour
        int definition = 0;
        int paintKit = 0;
        int rarityTier = 0;                      // items_game rarity (the item made)
        int quality = 4;
        float wearMin = 0.0f;
        float wearMax = 1.0f;
        bool statTrak = false;
        bool souvenir = false;
        double each = 0.0;                       // your price per item (USD)
        double market = 0.0;                     // its market price when placed
        int quantity = 1;
        int filled = 0;
        double held = 0.0;                       // what the wallet still holds for it (0: placed in free mode)
        std::uint64_t placedAt = 0;              // unix seconds
        std::string state = "open";              // open, filled, cancelled
    };
    // false + why: a bad price / quantity, not enough money, too many open orders
    bool PlaceOrder(BuyOrder order, std::string& error);
    bool CancelOrder(int id);                    // the rest of the held money back
    // Main thread, about once a second: what bot sellers fill now - one item each (`held` = its price was held: refund it
    // with RefundFill if the item can't be made)
    std::vector<BuyOrder> OrderFills();
    void RefundFill(const BuyOrder& fill);
    [[nodiscard]] nlohmann::json OrdersJson();
}
