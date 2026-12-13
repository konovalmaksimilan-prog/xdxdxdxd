#include "wallet.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <numeric>
#include <random>

#include "../../config/config.h"
#include "../../config/configmanager.h"

namespace
{
    struct Entry
    {
        std::uint64_t at = 0;    // unix seconds
        std::string what;
        double amount = 0.0;     // + in, - out
        double balance = 0.0;    // after it
    };

    struct CrashRound
    {
        int id = 0;
        double bet = 0.0;
        double crash = 1.0;
        bool open = true;
    };

    struct MinesRound
    {
        int id = 0;
        double bet = 0.0;
        int mines = 3;
        std::array<bool, 25> mine{};
        std::array<bool, 25> opened{};
        int safe = 0;
        bool open = true;
    };

    std::mutex g_mutex;
    bool g_on = true;
    double g_balance = Wallet::START_BALANCE;
    long long g_bonusDay = -1;       // the day the bonus was last taken (days since 1601), -1 = never
    int g_streak = 0;
    std::deque<Entry> g_history;     // newest first
    int g_games = 0;
    double g_wagered = 0.0;
    double g_won = 0.0;
    double g_bestWin = 0.0;
    std::vector<Wallet::Listing> g_listings;
    int g_nextListing = 1;
    std::vector<Wallet::BuyOrder> g_orders;
    int g_nextOrder = 1;
    ULONGLONG g_lastOrderTick = 0;
    std::vector<CrashRound> g_crash;
    std::vector<MinesRound> g_mines;
    int g_nextRound = 1;
    ULONGLONG g_lastTick = 0;
    std::mt19937_64 g_random{ std::random_device{}() };

    constexpr std::size_t HISTORY_KEPT = 100;
    constexpr std::size_t LISTINGS_KEPT = 60;    // active ones and the last finished
    constexpr int MAX_ACTIVE_LISTINGS = 40;
    constexpr std::size_t ORDERS_KEPT = 40;      // open ones and the last finished
    constexpr int MAX_OPEN_ORDERS = 20;
    constexpr int MAX_ORDER_QUANTITY = 20;

    constexpr const char* BOT_NAMES[] = {
        "eco_round", "pistol_pete_", "flashbang99", "molly_mike", "AWPaholic", "ct_spawn", "b_site_bob", "nova_nine", "smokecriminal",
        "deagle_dan", "rush_b_ronny", "tec9_tina", "knife_round", "clutch_or_kick", "half_buy", "force_buy_fred", "ninja_defuse",
        "boost_me_pls", "one_tap_tom", "spray_n_pray", "lurker_lou", "entry_eric", "silent_step", "economy_king",
    };

    bool Russian()
    {
        return Config::menu.language == 1;
    }

    double Cents(double dollars)
    {
        return std::round(dollars * 100.0) / 100.0;
    }

    double Random01()
    {
        return std::uniform_real_distribution<double>(0.0, 1.0)(g_random);
    }

    const char* BotName()
    {
        return BOT_NAMES[static_cast<std::size_t>(g_random() % std::size(BOT_NAMES))];
    }

    std::uint64_t Now()
    {
        FILETIME file{};
        GetSystemTimeAsFileTime(&file);
        const std::uint64_t ticks = (static_cast<std::uint64_t>(file.dwHighDateTime) << 32) | file.dwLowDateTime;
        return ticks / 10000000ull - 11644473600ull;
    }

    long long Today()
    {
        SYSTEMTIME local{};
        GetLocalTime(&local);
        local.wHour = local.wMinute = local.wSecond = local.wMilliseconds = 0;
        FILETIME file{};
        SystemTimeToFileTime(&local, &file);
        const std::uint64_t ticks = (static_cast<std::uint64_t>(file.dwHighDateTime) << 32) | file.dwLowDateTime;
        return static_cast<long long>(ticks / (10000000ull * 86400ull));
    }

    std::filesystem::path FilePath()
    {
        return internal_config::ConfigManager::GetConfigDirectory().parent_path() / "wallet.json";
    }

    // g_mutex held: the whole file, via a .tmp
    void SaveLocked()
    {
        nlohmann::json root;
        root["version"] = 1;
        root["on"] = g_on;
        root["balance"] = g_balance;
        root["bonus_day"] = g_bonusDay;
        root["streak"] = g_streak;
        root["stats"] = { { "games", g_games }, { "wagered", g_wagered }, { "won", g_won }, { "best", g_bestWin } };
        root["history"] = nlohmann::json::array();

        for (const Entry& entry : g_history)
            root["history"].push_back({ { "at", entry.at }, { "what", entry.what }, { "amount", entry.amount }, { "balance", entry.balance } });

        root["listings"] = nlohmann::json::array();

        for (const Wallet::Listing& l : g_listings)
            root["listings"].push_back({ { "id", l.id }, { "item", l.itemId }, { "name", l.name }, { "rarity", l.rarity }, { "ask", l.ask },
                { "market", l.market }, { "at", l.listedAt }, { "offer", l.offer }, { "offer_by", l.offerBy }, { "state", l.state },
                { "buyer", l.buyer }, { "paid", l.paid } });

        root["next_listing"] = g_nextListing;
        root["orders"] = nlohmann::json::array();

        for (const Wallet::BuyOrder& o : g_orders)
            root["orders"].push_back({ { "id", o.id }, { "name", o.name }, { "rarity", o.rarity }, { "def", o.definition }, { "paint", o.paintKit },
                { "tier", o.rarityTier }, { "quality", o.quality }, { "wmin", o.wearMin }, { "wmax", o.wearMax }, { "st", o.statTrak },
                { "sv", o.souvenir }, { "each", o.each }, { "market", o.market }, { "qty", o.quantity }, { "filled", o.filled },
                { "held", o.held }, { "at", o.placedAt }, { "state", o.state } });

        root["next_order"] = g_nextOrder;

        std::error_code error;
        const std::filesystem::path path = FilePath();
        std::filesystem::create_directories(path.parent_path(), error);
        const std::filesystem::path temporary = path.string() + ".tmp";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);

            if (!out)
                return;

            out << root.dump(1, '\t', false, nlohmann::json::error_handler_t::replace);
        }
        std::filesystem::rename(temporary, path, error);
    }

    // g_mutex held
    void RecordLocked(const std::string& what, double amount)
    {
        g_history.push_front({ Now(), what, Cents(amount), g_balance });

        while (g_history.size() > HISTORY_KEPT)
            g_history.pop_back();
    }

    // g_mutex held: a game's stake taken (games always use the balance - free mode is about cases, keys and the store)
    bool StakeLocked(double bet, std::string& error)
    {
        if (!std::isfinite(bet) || bet < 0.01)
        {
            error = Russian() ? "Ставка от 0.01" : "The smallest bet is 0.01";
            return false;
        }

        if (bet > g_balance + 1e-9)
        {
            error = Russian() ? "Не хватает денег в кошельке" : "Not enough in your wallet";
            return false;
        }

        g_balance = Cents(g_balance - bet);
        g_wagered += bet;
        ++g_games;
        return true;
    }

    // g_mutex held: a game's win paid
    void PayLocked(double paid, const std::string& what)
    {
        paid = Cents(paid);
        g_balance = Cents(g_balance + paid);
        g_won += paid;
        g_bestWin = std::max(g_bestWin, paid);
        RecordLocked(what, paid);
    }

    nlohmann::json Fail(const std::string& error)
    {
        return { { "ok", false }, { "error", error } };
    }

    double MinesMultiplier(int mines, int safe)
    {
        double multiplier = 0.97;

        for (int i = 0; i < safe; ++i)
            multiplier *= static_cast<double>(25 - i) / static_cast<double>(25 - mines - i);

        return std::floor(multiplier * 100.0) / 100.0;
    }

    template <typename Round>
    Round* FindRound(std::vector<Round>& rounds, int id)
    {
        const auto it = std::find_if(rounds.begin(), rounds.end(), [&](const Round& r) { return r.id == id; });
        return it != rounds.end() ? &*it : nullptr;
    }

    template <typename Round>
    void KeepFew(std::vector<Round>& rounds)
    {
        while (rounds.size() > 16)
            rounds.erase(rounds.begin());
    }

    std::string Money(double dollars)
    {
        char text[32];
        snprintf(text, sizeof(text), "$%.2f", dollars);
        return text;
    }
}

void Wallet::Load()
{
    std::lock_guard lock(g_mutex);
    std::ifstream in(FilePath(), std::ios::binary);

    if (!in)
    {
        RecordLocked(Russian() ? "Стартовый баланс" : "Starting balance", START_BALANCE);
        SaveLocked();
        return;
    }

    const nlohmann::json root = nlohmann::json::parse(in, nullptr, false);

    if (!root.is_object())
        return;   // a broken file stays as it is (the defaults hold until something changes)

    g_on = root.value("on", true);
    g_balance = Cents(std::max(0.0, root.value("balance", START_BALANCE)));
    g_bonusDay = root.value("bonus_day", -1LL);
    g_streak = root.value("streak", 0);

    if (const auto stats = root.find("stats"); stats != root.end() && stats->is_object())
    {
        g_games = stats->value("games", 0);
        g_wagered = stats->value("wagered", 0.0);
        g_won = stats->value("won", 0.0);
        g_bestWin = stats->value("best", 0.0);
    }

    if (const auto history = root.find("history"); history != root.end() && history->is_array())
        for (const auto& e : *history)
            if (e.is_object() && g_history.size() < HISTORY_KEPT)
                g_history.push_back({ e.value("at", 0ull), e.value("what", std::string()), e.value("amount", 0.0), e.value("balance", 0.0) });

    if (const auto listings = root.find("listings"); listings != root.end() && listings->is_array())
    {
        for (const auto& e : *listings)
        {
            if (!e.is_object())
                continue;

            Listing l;
            l.id = e.value("id", 0);
            l.itemId = e.value("item", 0ull);
            l.name = e.value("name", std::string());
            l.rarity = e.value("rarity", std::string());
            l.ask = e.value("ask", 0.0);
            l.market = e.value("market", 0.0);
            l.listedAt = e.value("at", 0ull);
            l.offer = e.value("offer", 0.0);
            l.offerBy = e.value("offer_by", std::string());
            l.state = e.value("state", std::string("listed"));
            l.buyer = e.value("buyer", std::string());
            l.paid = e.value("paid", 0.0);

            if (l.id > 0 && l.itemId != 0)
                g_listings.push_back(std::move(l));
        }
    }

    g_nextListing = std::max(root.value("next_listing", 1), 1);

    for (const Listing& l : g_listings)
        g_nextListing = std::max(g_nextListing, l.id + 1);

    if (const auto orders = root.find("orders"); orders != root.end() && orders->is_array())
    {
        for (const auto& e : *orders)
        {
            if (!e.is_object() || g_orders.size() >= ORDERS_KEPT)
                continue;

            BuyOrder o;
            o.id = e.value("id", 0);
            o.name = e.value("name", std::string());
            o.rarity = e.value("rarity", std::string());
            o.definition = e.value("def", 0);
            o.paintKit = e.value("paint", 0);
            o.rarityTier = e.value("tier", 0);
            o.quality = e.value("quality", 4);
            o.wearMin = e.value("wmin", 0.0f);
            o.wearMax = e.value("wmax", 1.0f);
            o.statTrak = e.value("st", false);
            o.souvenir = e.value("sv", false);
            o.each = e.value("each", 0.0);
            o.market = e.value("market", 0.0);
            o.quantity = std::clamp(e.value("qty", 1), 1, MAX_ORDER_QUANTITY);
            o.filled = std::clamp(e.value("filled", 0), 0, o.quantity);
            o.held = std::max(0.0, e.value("held", 0.0));
            o.placedAt = e.value("at", 0ull);
            o.state = e.value("state", std::string("open"));

            if (o.id > 0 && o.definition > 0)
                g_orders.push_back(std::move(o));
        }
    }

    g_nextOrder = std::max(root.value("next_order", 1), 1);

    for (const BuyOrder& o : g_orders)
        g_nextOrder = std::max(g_nextOrder, o.id + 1);
}

bool Wallet::On()
{
    std::lock_guard lock(g_mutex);
    return g_on;
}

void Wallet::SetOn(bool on)
{
    std::lock_guard lock(g_mutex);

    if (g_on == on)
        return;

    g_on = on;
    SaveLocked();
}

double Wallet::Balance()
{
    std::lock_guard lock(g_mutex);
    return g_balance;
}

bool Wallet::CanAfford(double dollars)
{
    std::lock_guard lock(g_mutex);
    return !g_on || dollars <= g_balance + 1e-9;
}

bool Wallet::Spend(double dollars, const std::string& what)
{
    std::lock_guard lock(g_mutex);

    if (!g_on || dollars <= 0.0)
        return true;

    dollars = Cents(dollars);

    if (dollars > g_balance + 1e-9)
        return false;

    g_balance = Cents(g_balance - dollars);
    RecordLocked(what, -dollars);
    SaveLocked();
    return true;
}

void Wallet::Add(double dollars, const std::string& what)
{
    if (dollars <= 0.0 || !std::isfinite(dollars))
        return;

    std::lock_guard lock(g_mutex);
    g_balance = Cents(g_balance + dollars);
    RecordLocked(what, dollars);
    SaveLocked();
}

Wallet::Bonus Wallet::BonusState()
{
    std::lock_guard lock(g_mutex);
    const long long today = Today();
    Bonus bonus;
    bonus.ready = g_bonusDay != today;
    bonus.streak = g_bonusDay == today - 1 || g_bonusDay == today ? g_streak : 0;
    const int next = g_bonusDay == today - 1 ? g_streak + 1 : 1;
    bonus.amount = 5.0 + std::min(next - 1, 10);
    return bonus;
}

double Wallet::ClaimBonus()
{
    std::lock_guard lock(g_mutex);
    const long long today = Today();

    if (g_bonusDay == today)
        return 0.0;

    g_streak = g_bonusDay == today - 1 ? g_streak + 1 : 1;
    g_bonusDay = today;
    const double amount = 5.0 + std::min(g_streak - 1, 10);
    g_balance = Cents(g_balance + amount);

    char what[96];
    snprintf(what, sizeof(what), Russian() ? "Ежедневный бонус (день %d подряд)" : "Daily bonus (day %d in a row)", g_streak);
    RecordLocked(what, amount);
    SaveLocked();
    return amount;
}

nlohmann::json Wallet::Json()
{
    std::lock_guard lock(g_mutex);
    const long long today = Today();
    const int next = g_bonusDay == today - 1 ? g_streak + 1 : 1;
    nlohmann::json root = {
        { "on", g_on }, { "balance", g_balance },
        { "bonus", { { "ready", g_bonusDay != today }, { "amount", 5.0 + std::min(next - 1, 10) },
            { "streak", g_bonusDay == today - 1 || g_bonusDay == today ? g_streak : 0 } } },
        { "stats", { { "games", g_games }, { "wagered", g_wagered }, { "won", g_won }, { "best", g_bestWin } } },
        { "history", nlohmann::json::array() },
    };

    for (std::size_t i = 0; i < g_history.size() && i < 40; ++i)
        root["history"].push_back({ { "at", g_history[i].at }, { "what", g_history[i].what }, { "amount", g_history[i].amount },
            { "balance", g_history[i].balance } });

    return root;
}

// ── games ──

nlohmann::json Wallet::Coinflip(double bet, int side)
{
    std::lock_guard lock(g_mutex);
    std::string error;

    if (!StakeLocked(bet, error))
        return Fail(error);

    const int result = static_cast<int>(g_random() % 2);
    const bool win = result == (side == 1 ? 1 : 0);
    const double paid = win ? Cents(bet * 1.95) : 0.0;

    if (win)
        PayLocked(paid, (Russian() ? "Монетка: выигрыш " : "Coinflip: won ") + Money(paid - bet));
    else
        RecordLocked(Russian() ? "Монетка: проигрыш" : "Coinflip: lost", -bet);

    SaveLocked();
    return { { "ok", true }, { "result", result }, { "win", win }, { "paid", paid }, { "balance", g_balance } };
}

nlohmann::json Wallet::CrashStart(double bet)
{
    std::lock_guard lock(g_mutex);
    std::string error;

    if (!StakeLocked(bet, error))
        return Fail(error);

    // a crash point with a 3% edge: 0.97 / (1 - u), from 1.00 up, at most 1000x
    const double u = std::min(Random01(), 0.999999);
    const double crash = std::clamp(std::floor(97.0 / (1.0 - u)) / 100.0, 1.0, 1000.0);

    CrashRound round;
    round.id = g_nextRound++;
    round.bet = Cents(bet);
    round.crash = crash;
    g_crash.push_back(round);
    KeepFew(g_crash);
    RecordLocked(Russian() ? "Краш: ставка" : "Crash: bet", -bet);
    SaveLocked();
    return { { "ok", true }, { "round", round.id }, { "crash", crash }, { "balance", g_balance } };
}

nlohmann::json Wallet::CrashCashOut(int id, double multiplier)
{
    std::lock_guard lock(g_mutex);
    CrashRound* round = FindRound(g_crash, id);

    if (!round || !round->open)
        return Fail(Russian() ? "Раунд уже закончился" : "That round is over");

    round->open = false;
    multiplier = std::floor(multiplier * 100.0) / 100.0;

    if (!std::isfinite(multiplier) || multiplier < 1.0 || multiplier > round->crash)
    {
        SaveLocked();
        return { { "ok", true }, { "win", false }, { "crash", round->crash }, { "balance", g_balance } };
    }

    const double paid = Cents(round->bet * multiplier);
    char what[96];
    snprintf(what, sizeof(what), Russian() ? "Краш: забрал на %.2fx" : "Crash: cashed out at %.2fx", multiplier);
    PayLocked(paid, what);
    SaveLocked();
    return { { "ok", true }, { "win", true }, { "paid", paid }, { "crash", round->crash }, { "balance", g_balance } };
}

nlohmann::json Wallet::MinesStart(double bet, int mines)
{
    std::lock_guard lock(g_mutex);

    if (mines < 1 || mines > 24)
        return Fail(Russian() ? "Мин: от 1 до 24" : "Mines: 1 to 24");

    std::string error;

    if (!StakeLocked(bet, error))
        return Fail(error);

    MinesRound round;
    round.id = g_nextRound++;
    round.bet = Cents(bet);
    round.mines = mines;
    std::array<int, 25> cells{};
    std::iota(cells.begin(), cells.end(), 0);
    std::shuffle(cells.begin(), cells.end(), g_random);

    for (int i = 0; i < mines; ++i)
        round.mine[cells[i]] = true;

    g_mines.push_back(round);
    KeepFew(g_mines);
    RecordLocked(Russian() ? "Мины: ставка" : "Mines: bet", -bet);
    SaveLocked();
    return { { "ok", true }, { "round", round.id }, { "next", MinesMultiplier(mines, 1) }, { "balance", g_balance } };
}

nlohmann::json Wallet::MinesOpen(int id, int cell)
{
    std::lock_guard lock(g_mutex);
    MinesRound* round = FindRound(g_mines, id);

    if (!round || !round->open || cell < 0 || cell >= 25)
        return Fail(Russian() ? "Раунд уже закончился" : "That round is over");

    const auto allMines = [&]
    {
        nlohmann::json list = nlohmann::json::array();
        for (int i = 0; i < 25; ++i)
            if (round->mine[i])
                list.push_back(i);
        return list;
    };

    if (round->opened[cell])
        return { { "ok", true }, { "mine", false }, { "multiplier", MinesMultiplier(round->mines, round->safe) }, { "balance", g_balance } };

    round->opened[cell] = true;

    if (round->mine[cell])
    {
        round->open = false;
        SaveLocked();
        return { { "ok", true }, { "mine", true }, { "mines", allMines() }, { "balance", g_balance } };
    }

    ++round->safe;
    const double multiplier = MinesMultiplier(round->mines, round->safe);

    // every safe cell found: paid there and then
    if (round->safe == 25 - round->mines)
    {
        round->open = false;
        const double paid = Cents(round->bet * multiplier);
        char what[96];
        snprintf(what, sizeof(what), Russian() ? "Мины: всё поле, %.2fx" : "Mines: cleared the board, %.2fx", multiplier);
        PayLocked(paid, what);
        SaveLocked();
        return { { "ok", true }, { "mine", false }, { "multiplier", multiplier }, { "done", true }, { "paid", paid }, { "mines", allMines() },
            { "balance", g_balance } };
    }

    return { { "ok", true }, { "mine", false }, { "multiplier", multiplier }, { "next", MinesMultiplier(round->mines, round->safe + 1) },
        { "balance", g_balance } };
}

nlohmann::json Wallet::MinesCashOut(int id)
{
    std::lock_guard lock(g_mutex);
    MinesRound* round = FindRound(g_mines, id);

    if (!round || !round->open)
        return Fail(Russian() ? "Раунд уже закончился" : "That round is over");

    round->open = false;
    const double multiplier = round->safe > 0 ? MinesMultiplier(round->mines, round->safe) : 1.0;
    const double paid = Cents(round->bet * multiplier);
    char what[96];
    snprintf(what, sizeof(what), Russian() ? "Мины: забрал на %.2fx" : "Mines: cashed out at %.2fx", multiplier);
    PayLocked(paid, what);
    SaveLocked();

    nlohmann::json mines = nlohmann::json::array();
    for (int i = 0; i < 25; ++i)
        if (round->mine[i])
            mines.push_back(i);

    return { { "ok", true }, { "paid", paid }, { "multiplier", multiplier }, { "mines", mines }, { "balance", g_balance } };
}

// ── the Market's listings ──

bool Wallet::List(std::uint64_t itemId, const std::string& name, const std::string& rarity, double ask, double market)
{
    std::lock_guard lock(g_mutex);
    const int active = static_cast<int>(std::count_if(g_listings.begin(), g_listings.end(), [](const Listing& l) { return l.state == "listed"; }));

    if (ask < 0.03 || !std::isfinite(ask) || active >= MAX_ACTIVE_LISTINGS ||
        std::any_of(g_listings.begin(), g_listings.end(), [&](const Listing& l) { return l.itemId == itemId && l.state == "listed"; }))
        return false;

    Listing listing;
    listing.id = g_nextListing++;
    listing.itemId = itemId;
    listing.name = name;
    listing.rarity = rarity;
    listing.ask = Cents(ask);
    listing.market = Cents(market);
    listing.listedAt = Now();
    g_listings.push_back(std::move(listing));

    // the oldest finished ones go first
    while (g_listings.size() > LISTINGS_KEPT)
    {
        const auto finished = std::find_if(g_listings.begin(), g_listings.end(), [](const Listing& l) { return l.state != "listed"; });

        if (finished == g_listings.end())
            break;

        g_listings.erase(finished);
    }

    SaveLocked();
    return true;
}

bool Wallet::CancelListing(int id)
{
    std::lock_guard lock(g_mutex);

    for (Listing& l : g_listings)
    {
        if (l.id == id && l.state == "listed")
        {
            l.state = "cancelled";
            SaveLocked();
            return true;
        }
    }

    return false;
}

bool Wallet::DeclineOffer(int id)
{
    std::lock_guard lock(g_mutex);

    for (Listing& l : g_listings)
    {
        if (l.id == id && l.state == "listed" && l.offer > 0.0)
        {
            l.offer = 0.0;
            l.offerBy.clear();
            SaveLocked();
            return true;
        }
    }

    return false;
}

bool Wallet::AcceptOffer(int id, Sale& sale)
{
    std::lock_guard lock(g_mutex);

    for (Listing& l : g_listings)
    {
        if (l.id != id || l.state != "listed" || l.offer <= 0.0)
            continue;

        l.state = "sold";
        l.buyer = l.offerBy;
        l.paid = Cents(l.offer * (1.0 - MARKET_FEE));
        g_balance = Cents(g_balance + l.paid);
        RecordLocked((Russian() ? "Маркет: продано " : "Market: sold ") + l.name, l.paid);
        SaveLocked();
        sale = { l.itemId, l.name, l.paid, l.buyer };
        return true;
    }

    return false;
}

std::vector<Wallet::Sale> Wallet::Tick(bool (*exists)(std::uint64_t itemId))
{
    std::vector<Sale> sales;
    const ULONGLONG now = GetTickCount64();
    std::lock_guard lock(g_mutex);

    if (now - g_lastTick < 1000)
        return sales;

    const double seconds = g_lastTick ? std::min(10.0, static_cast<double>(now - g_lastTick) / 1000.0) : 1.0;
    g_lastTick = now;
    bool changed = false;

    for (Listing& l : g_listings)
    {
        if (l.state != "listed")
            continue;

        if (exists && !exists(l.itemId))
        {
            l.state = "gone";
            changed = true;
            continue;
        }

        // how likely a buyer comes in a minute: at or under the market price soon, well over it hardly ever
        const double ratio = l.market > 0.0 ? l.ask / l.market : 1.0;
        const double perMinute = ratio <= 0.9 ? 0.9 : ratio <= 1.0 ? 0.55 : ratio <= 1.1 ? 0.22 : ratio <= 1.25 ? 0.07 : ratio <= 1.5 ? 0.02 : 0.004;
        const double chance = 1.0 - std::pow(1.0 - perMinute, seconds / 60.0);

        if (Random01() < chance)
        {
            l.state = "sold";
            l.buyer = BotName();
            l.paid = Cents(l.ask * (1.0 - MARKET_FEE));
            g_balance = Cents(g_balance + l.paid);
            RecordLocked((Russian() ? "Маркет: продано " : "Market: sold ") + l.name, l.paid);
            sales.push_back({ l.itemId, l.name, l.paid, l.buyer });
            changed = true;
            continue;
        }

        // asking a lot more: now and then a buyer offers less
        if (l.offer <= 0.0 && ratio > 1.08 && l.market > 0.0 && Random01() < 1.0 - std::pow(1.0 - 0.3, seconds / 60.0))
        {
            l.offer = Cents(l.market * (0.9 + 0.12 * Random01()));
            l.offerBy = BotName();
            changed = true;
        }
    }

    if (changed)
        SaveLocked();

    return sales;
}

nlohmann::json Wallet::ListingsJson()
{
    std::lock_guard lock(g_mutex);
    nlohmann::json list = nlohmann::json::array();

    for (auto it = g_listings.rbegin(); it != g_listings.rend(); ++it)
        list.push_back({ { "id", it->id }, { "name", it->name }, { "rarity", it->rarity }, { "ask", it->ask }, { "market", it->market },
            { "at", it->listedAt }, { "offer", it->offer }, { "offerBy", it->offerBy }, { "state", it->state }, { "buyer", it->buyer },
            { "paid", it->paid } });

    return list;
}

bool Wallet::Listed(std::uint64_t itemId)
{
    std::lock_guard lock(g_mutex);
    return std::any_of(g_listings.begin(), g_listings.end(), [&](const Listing& l) { return l.itemId == itemId && l.state == "listed"; });
}

// ── buy orders ──
namespace
{
    // g_mutex held: finished orders beyond what's kept go (the oldest first)
    void TrimOrdersLocked()
    {
        while (g_orders.size() > ORDERS_KEPT)
        {
            const auto finished = std::find_if(g_orders.begin(), g_orders.end(), [](const Wallet::BuyOrder& o) { return o.state != "open"; });

            if (finished == g_orders.end())
                break;

            g_orders.erase(finished);
        }
    }
}

bool Wallet::PlaceOrder(BuyOrder order, std::string& error)
{
    std::lock_guard lock(g_mutex);
    const bool russian = Russian();
    order.each = Cents(order.each);

    if (!std::isfinite(order.each) || order.each < 0.03 || order.each > 100000.0 || order.quantity < 1 || order.quantity > MAX_ORDER_QUANTITY ||
        order.definition <= 0 || order.market <= 0.0)
    {
        error = russian ? "Неверная цена или количество" : "That price or quantity doesn't work";
        return false;
    }

    if (std::count_if(g_orders.begin(), g_orders.end(), [](const BuyOrder& o) { return o.state == "open"; }) >= MAX_OPEN_ORDERS)
    {
        error = russian ? "Слишком много открытых заказов" : "Too many open buy orders - cancel one first";
        return false;
    }

    const double total = Cents(order.each * order.quantity);

    if (g_on && total > g_balance + 1e-9)
    {
        error = russian ? "Не хватает денег в кошельке" : "Not enough in your wallet";
        return false;
    }

    order.id = g_nextOrder++;
    order.filled = 0;
    order.state = "open";
    order.placedAt = Now();
    order.held = g_on ? total : 0.0;

    if (g_on)
    {
        g_balance = Cents(g_balance - total);
        RecordLocked((russian ? "Leem: заказ на покупку - " : "Leem: buy order - ") + order.name, -total);
    }

    g_orders.push_back(std::move(order));
    TrimOrdersLocked();
    SaveLocked();
    return true;
}

bool Wallet::CancelOrder(int id)
{
    std::lock_guard lock(g_mutex);
    const auto it = std::find_if(g_orders.begin(), g_orders.end(), [&](const BuyOrder& o) { return o.id == id && o.state == "open"; });

    if (it == g_orders.end())
        return false;

    it->state = "cancelled";

    if (it->held > 0.0)
    {
        const double back = Cents(it->held);
        it->held = 0.0;
        g_balance = Cents(g_balance + back);
        RecordLocked((Russian() ? "Leem: заказ отменён - " : "Leem: buy order cancelled - ") + it->name, back);
    }

    SaveLocked();
    return true;
}

std::vector<Wallet::BuyOrder> Wallet::OrderFills()
{
    std::vector<BuyOrder> fills;
    const ULONGLONG now = GetTickCount64();
    std::lock_guard lock(g_mutex);

    if (now - g_lastOrderTick < 1000)
        return fills;

    g_lastOrderTick = now;

    for (BuyOrder& order : g_orders)
    {
        if (order.state != "open" || order.filled >= order.quantity)
            continue;

        // at the market price or over: a seller within a minute or so; 90%: a few minutes; 80%: ~10 min; under 70%: never
        const double ratio = order.market > 0.0 ? order.each / order.market : 0.0;
        const double chance = ratio >= 1.0 ? 0.04 : ratio < 0.7 ? 0.0 : 0.04 * std::exp(16.0 * (ratio - 1.0));

        if (Random01() >= chance)
            continue;

        BuyOrder fill = order;
        fill.quantity = 1;
        fill.held = order.held > 0.0 ? std::min(order.held, order.each) : 0.0;
        order.held = Cents(std::max(0.0, order.held - fill.held));
        ++order.filled;

        if (order.filled >= order.quantity)
        {
            order.state = "filled";
            order.held = 0.0;
        }

        RecordLocked((Russian() ? "Leem: заказ выполнен - " : "Leem: buy order filled - ") + order.name + " (" + BotName() + ")", 0.0);
        fills.push_back(std::move(fill));
    }

    if (!fills.empty())
        SaveLocked();

    return fills;
}

void Wallet::RefundFill(const BuyOrder& fill)
{
    if (fill.held <= 0.0)
        return;

    Add(fill.held, (Russian() ? "Leem: возврат за заказ - " : "Leem: buy order refund - ") + fill.name);
}

nlohmann::json Wallet::OrdersJson()
{
    std::lock_guard lock(g_mutex);
    nlohmann::json list = nlohmann::json::array();

    for (auto it = g_orders.rbegin(); it != g_orders.rend(); ++it)
        list.push_back({ { "id", it->id }, { "name", it->name }, { "rarity", it->rarity }, { "def", it->definition }, { "paint", it->paintKit },
            { "st", it->statTrak }, { "sv", it->souvenir }, { "wmin", it->wearMin }, { "wmax", it->wearMax }, { "each", it->each },
            { "market", it->market }, { "qty", it->quantity }, { "filled", it->filled }, { "at", it->placedAt }, { "state", it->state } });

    return list;
}
