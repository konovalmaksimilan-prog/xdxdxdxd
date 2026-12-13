#include "leem.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <thread>

#include "leem_page.h"
#include "leem_page_more.h"
#include "leem_page_item.h"
#include "prices.h"
#include "unboxer.h"
#include "wallet.h"
#include "../../config/config.h"
#include "../../../../external/json/json.hpp"

#pragma comment(lib, "ws2_32.lib")

// The server: one thread, 127.0.0.1 only (another PC can't reach it; nothing here goes online), a port Windows picks.
// Its pages live under /leem/<token>/ - the token is the order's, unguessable.
namespace
{
    struct Stored
    {
        Leem::Order order;
        std::string state = "pending";   // pending, processing, done, failed, cancelled
        std::string message;
        ULONGLONG at = 0;

        // Explore more
        int exploreBatch = 0;            // the last batch the page asked for
        int exploreReady = 0;            // the batch `explore` holds
        int exploreVersion = 0;          // goes up each time `explore` grows (the page's "more")
        std::string exploreCategory;
        std::vector<Leem::Offer> explore;
        std::vector<std::uint8_t> imageState;   // per offer: 0 coming, 1 there, 2 none
        std::string buyState;            // "", processing, done, failed: the last explore purchase
        std::string buyMessage;
        int itemBatch = 0;               // the item page's batch and its wear tabs / prices (SetItemInfo)
        std::string itemInfo;
        int extraBatch = 0;              // the list `extras` belongs to: its stickers' / charms' pictures by key
        std::map<std::string, std::vector<std::uint8_t>> extras;
    };

    // "find:<page>:<type>:<quality>:<rarity>:<exterior>:<sort>:<text %-encoded>": a page of the market search
    bool FindCategory(const std::string& category)
    {
        if (category.rfind("find:", 0) != 0 || category.size() > 200)
            return false;

        return std::all_of(category.begin() + 5, category.end(), [](char c)
        {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ':' || c == '%' || c == '-' || c == '.' || c == '_' || c == '+';
        });
    }

    // "item:<batch>:<index>": the item page of a card in one of the page's lists
    bool ItemCategory(const std::string& category)
    {
        if (category.rfind("item:", 0) != 0 || category.size() > 24)
            return false;

        int colons = 0;
        for (std::size_t i = 5; i < category.size(); ++i)
        {
            if (category[i] == ':')
                ++colons;
            else if (category[i] < '0' || category[i] > '9')
                return false;
        }

        return colons == 1 && category.back() != ':' && category[5] != ':';
    }

    struct ExploreRequest
    {
        std::string token;
        std::string category;
        int batch = 0;
        bool more = false;
    };

    constexpr std::size_t MAX_EXPLORE_ITEMS = 240;

    // an offer without a picture: a star, like the page's own
    constexpr const char* NO_PICTURE_SVG = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 120 90'><path d='M60 30l6.2 12.6 13.8 2-10 9.8 2.4 13.8L60 61.7l-12.4 6.5 2.4-13.8-10-9.8 13.8-2z' fill='#61686d'/></svg>";

    struct ExplorePurchase
    {
        std::string token;
        std::vector<std::pair<int, int>> picks;   // (batch, index): a cart keeps things from the categories it went through
    };

    constexpr int MAX_EXPLORE_PICKS = 120;
    // + the Market's: "market" (other people's listings, bots) and "mine" (your Lootline items, to sell)
    constexpr const char* EXPLORE_CATEGORIES[] = { "random", "skins", "gold", "cases", "stickers", "charms", "market", "mine", "store" };

    std::mutex g_mutex;
    std::vector<Stored> g_orders;                               // the last few (a page may be reloaded)
    std::vector<std::pair<std::string, bool>> g_results;        // pressed Purchase (true) / Cancel (false), for the main thread
    std::vector<ExploreRequest> g_exploreRequests;              // for the main thread
    std::vector<ExplorePurchase> g_explorePurchases;

    std::atomic<bool> g_gotoInventory{ false };                // the page's "Inventory"
    std::atomic<bool> g_openMenu{ false };                     // ... "Lootline"

    SOCKET g_listen = INVALID_SOCKET;
    std::thread g_thread;
    std::atomic<bool> g_running{ false };
    int g_port = 0;
    bool g_wsa = false;

    std::string NewToken()
    {
        std::random_device device;
        char text[33];

        for (int i = 0; i < 4; ++i)
            snprintf(text + i * 8, 9, "%08x", device());

        return text;
    }

    void SendAll(SOCKET socket, const char* data, std::size_t size)
    {
        while (size > 0)
        {
            const int sent = send(socket, data, static_cast<int>(std::min<std::size_t>(size, 64 * 1024)), 0);

            if (sent <= 0)
                return;

            data += sent;
            size -= static_cast<std::size_t>(sent);
        }
    }

    void Reply(SOCKET socket, int status, const char* type, const void* body, std::size_t size, bool cache = false)
    {
        const char* text = status == 200 ? "OK" : status == 204 ? "No Content" : status == 404 ? "Not Found" : "Bad Request";
        char header[256];
        const int length = snprintf(header, sizeof(header),
            "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: %s\r\nConnection: close\r\n\r\n",
            status, text, type, size, cache ? "private, max-age=900" : "no-store");
        SendAll(socket, header, static_cast<std::size_t>(length));

        if (body && size)
            SendAll(socket, static_cast<const char*>(body), size);
    }

    void ReplyText(SOCKET socket, int status, const char* type, const std::string& body)
    {
        Reply(socket, status, type, body.data(), body.size());
    }

    void ReplyJson(SOCKET socket, const nlohmann::json& json)
    {
        ReplyText(socket, 200, "application/json", json.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
    }

    // the wallet as the page shows it: + the currency and how much of it a dollar is
    nlohmann::json WalletView()
    {
        nlohmann::json view = Wallet::Json();
        const double perDollar = Prices::PerDollar();
        view["currency"] = Prices::CurrencyCode(Prices::CurrencyIndex());
        view["rate"] = perDollar > 0.0 ? perDollar : 1.0;
        return view;
    }

    // "123" (US cents in the address) -> dollars
    double DollarsOf(const std::string& cents)
    {
        return static_cast<double>(std::strtoll(cents.c_str(), nullptr, 10)) / 100.0;
    }

    bool YourItem(std::uint64_t id)
    {
        if (id == 0)
            return false;

        const std::vector<Unboxer::Item> items = Unboxer::Items();
        return std::any_of(items.begin(), items.end(), [&](const Unboxer::Item& item) { return item.id == id; });
    }

    // the page with its order in it
    std::string Page(const Stored& stored)
    {
        nlohmann::json order;
        order["lang"] = stored.order.russian ? "ru" : "en";
        order["total"] = stored.order.total;
        order["lines"] = nlohmann::json::array();

        for (const Leem::Line& line : stored.order.lines)
            order["lines"].push_back({ { "name", line.name }, { "price", line.price }, { "rarity", line.rarity }, { "count", line.count },
                { "img", !line.image.empty() }, { "refused", line.refused } });

        // "</" can't end the page's script early
        std::string json = order.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);

        for (std::size_t at = json.find("</"); at != std::string::npos; at = json.find("</", at + 2))
            json.replace(at, 2, "<\\/");

        std::string page = LEEM_PAGE;
        const std::string marker = "/*LEEM_ORDER*/null";

        if (const std::size_t at = page.find(marker); at != std::string::npos)
            page.replace(at, marker.size(), json);

        // the Market, Games and Wallet pages (leem_page_more.h)
        const std::string more = "<!--LEEM_MORE-->";

        if (const std::size_t at = page.find(more); at != std::string::npos)
            page.replace(at, more.size(), std::string(LEEM_PAGE_MORE) + LEEM_PAGE_ITEM);   // + the item page (leem_page_item.h)

        return page;
    }

    void Handle(SOCKET client)
    {
        // the request's head (bodies aren't needed: the path says it all)
        std::string request;
        char buffer[4096];

        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 16 * 1024)
        {
            const int got = recv(client, buffer, sizeof(buffer), 0);

            if (got <= 0)
                break;

            request.append(buffer, static_cast<std::size_t>(got));
        }

        const std::size_t firstSpace = request.find(' ');
        const std::size_t secondSpace = firstSpace == std::string::npos ? std::string::npos : request.find(' ', firstSpace + 1);

        if (secondSpace == std::string::npos)
        {
            ReplyText(client, 400, "text/plain", "bad request");
            return;
        }

        const std::string method = request.substr(0, firstSpace);
        std::string path = request.substr(firstSpace + 1, secondSpace - firstSpace - 1);

        if (const std::size_t query = path.find('?'); query != std::string::npos)
            path.resize(query);

        // /leem/<token>[/<what>[/<n>]]
        std::vector<std::string> parts;

        for (std::size_t at = 0; at < path.size();)
        {
            const std::size_t next = path.find('/', at);
            const std::string part = path.substr(at, next == std::string::npos ? std::string::npos : next - at);

            if (!part.empty())
                parts.push_back(part);

            if (next == std::string::npos)
                break;

            at = next + 1;
        }

        if (parts.size() < 2 || parts[0] != "leem")
        {
            ReplyText(client, 404, "text/plain", "not found");
            return;
        }

        std::lock_guard lock(g_mutex);
        const auto it = std::find_if(g_orders.begin(), g_orders.end(), [&](const Stored& s) { return s.order.token == parts[1]; });

        if (it == g_orders.end())
        {
            ReplyText(client, 404, "text/plain", "no such order");
            return;
        }

        const std::string what = parts.size() > 2 ? parts[2] : "";

        if (method == "GET" && what.empty())
        {
            ReplyText(client, 200, "text/html; charset=utf-8", Page(*it));
        }
        else if (method == "GET" && what == "img" && parts.size() > 3)
        {
            const int index = std::atoi(parts[3].c_str());

            if (index < 0 || index >= static_cast<int>(it->order.lines.size()) || it->order.lines[index].image.empty())
            {
                ReplyText(client, 404, "text/plain", "no picture");
                return;
            }

            const std::vector<std::uint8_t>& image = it->order.lines[index].image;
            const bool jpeg = image.size() > 2 && image[0] == 0xFF && image[1] == 0xD8;
            Reply(client, 200, jpeg ? "image/jpeg" : "image/png", image.data(), image.size());
        }
        else if (method == "GET" && what == "state")
        {
            const nlohmann::json state = { { "state", it->state }, { "message", it->message } };
            ReplyText(client, 200, "application/json", state.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
        }
        // Explore more: POST explore/<category> asks for a new batch; explore-state has it (and the last purchase's state)
        else if (method == "POST" && what == "explore" && parts.size() > 3)
        {
            const std::string& category = parts[3];

            if (!ItemCategory(category) && !FindCategory(category) &&
                std::none_of(std::begin(EXPLORE_CATEGORIES), std::end(EXPLORE_CATEGORIES), [&](const char* c) { return category == c; }))
            {
                ReplyText(client, 400, "application/json", "{\"ok\":false}");
                return;
            }

            const int batch = ++it->exploreBatch;
            it->exploreCategory = category;
            g_exploreRequests.erase(std::remove_if(g_exploreRequests.begin(), g_exploreRequests.end(),
                [&](const ExploreRequest& r) { return r.token == it->order.token; }), g_exploreRequests.end());   // only the newest
            g_exploreRequests.push_back({ it->order.token, category, batch, false });
            ReplyText(client, 200, "application/json", "{\"ok\":true,\"batch\":" + std::to_string(batch) + "}");
        }
        // the page scrolled to its end: more of the same, added to the batch
        else if (method == "POST" && what == "explore-more")
        {
            const bool can = it->exploreBatch > 0 && it->exploreReady == it->exploreBatch && it->explore.size() < MAX_EXPLORE_ITEMS &&
                std::none_of(g_exploreRequests.begin(), g_exploreRequests.end(), [&](const ExploreRequest& r) { return r.token == it->order.token; });

            if (can)
                g_exploreRequests.push_back({ it->order.token, it->exploreCategory, it->exploreBatch, true });

            ReplyText(client, 200, "application/json", std::string("{\"ok\":") + (can ? "true" : "false") + ",\"version\":" +
                std::to_string(it->exploreVersion) + "}");
        }
        else if (method == "GET" && what == "explore-state")
        {
            nlohmann::json state = { { "batch", it->exploreBatch }, { "ready", it->exploreReady == it->exploreBatch && it->exploreBatch > 0 },
                { "version", it->exploreVersion }, { "full", it->explore.size() >= MAX_EXPLORE_ITEMS },
                { "buy", it->buyState }, { "message", it->buyMessage }, { "currency", Prices::CurrencyCode(Prices::CurrencyIndex()) },
                { "items", nlohmann::json::array() } };

            if (state["ready"].get<bool>())
            {
                for (const Leem::Offer& offer : it->explore)
                {
                    nlohmann::json row = { { "name", offer.name }, { "sub", offer.sub }, { "price", offer.price }, { "value", offer.value },
                        { "rarity", offer.rarity }, { "kind", offer.kind }, { "img", true }, { "usd", offer.dollars },
                        { "listed", offer.itemId != 0 && Wallet::Listed(offer.itemId) }, { "gone", it->exploreCategory == "mine" && offer.itemId == 0 } };

                    if (offer.tier >= 0 || offer.tier == -2)
                    {
                        row["wear"] = offer.wear;
                        row["seed"] = offer.seed;
                        row["st"] = offer.statTrak;
                        row["sv"] = offer.souvenir;
                        row["tier"] = offer.tier;
                        row["seller"] = offer.seller;
                    }

                    if (offer.quantity >= 0)
                        row["qty"] = offer.quantity;

                    if (!offer.stickers.empty())
                    {
                        row["stk"] = offer.stickers;
                        row["stkn"] = offer.stickerNames;
                    }

                    if (offer.charm)
                    {
                        row["chm"] = offer.charm;
                        row["chmn"] = offer.charmName;
                    }

                    state["items"].push_back(std::move(row));
                }

                // the item page / market search: its wear tabs and prices / its page numbers
                if ((ItemCategory(it->exploreCategory) || FindCategory(it->exploreCategory)) && it->itemBatch == it->exploreReady && !it->itemInfo.empty())
                    state["info"] = nlohmann::json::parse(it->itemInfo, nullptr, false);
            }

            ReplyText(client, 200, "application/json", state.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
        }
        // a picture: there (cached by the page: its address has the batch in it), none (a star), or still being made (404:
        // the page asks again a moment later)
        // ximg/<batch>/<i>: an older batch's picture is the page's own (it keeps what it loaded)
        else if (method == "GET" && what == "ximg" && parts.size() > 4)
        {
            const int batch = std::atoi(parts[3].c_str());
            const int index = std::atoi(parts[4].c_str());

            if (batch != it->exploreReady || index < 0 || index >= static_cast<int>(it->explore.size()) ||
                index >= static_cast<int>(it->imageState.size()))
            {
                ReplyText(client, 404, "text/plain", "no picture");
                return;
            }

            if (it->imageState[index] == 0)
            {
                ReplyText(client, 404, "text/plain", "coming");
                return;
            }

            const std::vector<std::uint8_t>& image = it->explore[index].image;

            if (it->imageState[index] == 2 || image.empty())
            {
                Reply(client, 200, "image/svg+xml", NO_PICTURE_SVG, std::strlen(NO_PICTURE_SVG), true);
                return;
            }

            const bool jpeg = image.size() > 2 && image[0] == 0xFF && image[1] == 0xD8;
            Reply(client, 200, jpeg ? "image/jpeg" : "image/png", image.data(), image.size(), true);
        }
        // eimg/<batch>/<key>: a sticker's / charm's picture on the item page's listings (404 "coming" until it's made)
        else if (method == "GET" && what == "eimg" && parts.size() > 4)
        {
            const auto found = it->extras.find(parts[4]);

            if (std::atoi(parts[3].c_str()) != it->extraBatch || found == it->extras.end())
            {
                ReplyText(client, 404, "text/plain", "coming");
                return;
            }

            if (found->second.empty())
            {
                Reply(client, 200, "image/svg+xml", NO_PICTURE_SVG, std::strlen(NO_PICTURE_SVG), true);
                return;
            }

            const bool jpeg = found->second.size() > 2 && found->second[0] == 0xFF && found->second[1] == 0xD8;
            Reply(client, 200, jpeg ? "image/jpeg" : "image/png", found->second.data(), found->second.size(), true);
        }
        // POST xbuy/<batch:i,batch:i,...>: the cart bought (the main thread checks each one against the lists it rolled)
        else if (method == "POST" && what == "xbuy" && parts.size() > 3)
        {
            std::vector<std::pair<int, int>> picks;

            for (const char* p = parts[3].c_str(); *p;)
            {
                char* end = nullptr;
                const long batch = std::strtol(p, &end, 10);

                if (end == p || *end != ':')
                    break;

                const char* indexAt = end + 1;
                const long index = std::strtol(indexAt, &end, 10);

                if (end == indexAt)
                    break;

                const std::pair<int, int> pick{ static_cast<int>(batch), static_cast<int>(index) };

                if (batch > 0 && batch <= it->exploreBatch && index >= 0 && index < static_cast<long>(MAX_EXPLORE_ITEMS) &&
                    std::find(picks.begin(), picks.end(), pick) == picks.end() && picks.size() < MAX_EXPLORE_PICKS)
                    picks.push_back(pick);

                p = *end == ',' ? end + 1 : end;
            }

            if (picks.empty() || it->buyState == "processing")
            {
                ReplyText(client, 400, "application/json", "{\"ok\":false}");
                return;
            }

            it->buyState = "processing";
            it->buyMessage.clear();
            g_explorePurchases.push_back({ it->order.token, std::move(picks) });
            ReplyText(client, 200, "application/json", "{\"ok\":true}");
        }
        // ── the wallet ──
        else if (method == "GET" && what == "wallet")
        {
            ReplyJson(client, WalletView());
        }
        else if (method == "POST" && what == "wallet" && parts.size() > 3)
        {
            if (parts[3] == "bonus")
                Wallet::ClaimBonus();
            else if (parts[3] == "mode" && parts.size() > 4)
                Wallet::SetOn(parts[4] == "on");

            ReplyJson(client, WalletView());
        }
        // ── the games: game/<name>/<action>/... (bets in US cents) ──
        else if (method == "POST" && what == "game" && parts.size() > 4)
        {
            const std::string& game = parts[3];
            const std::string& action = parts[4];
            const std::string a = parts.size() > 5 ? parts[5] : "";
            const std::string b = parts.size() > 6 ? parts[6] : "";
            nlohmann::json answer = { { "ok", false } };

            if (game == "coinflip" && action == "flip")
                answer = Wallet::Coinflip(DollarsOf(a), std::atoi(b.c_str()));
            else if (game == "crash" && action == "start")
                answer = Wallet::CrashStart(DollarsOf(a));
            else if (game == "crash" && action == "cash")
                answer = Wallet::CrashCashOut(std::atoi(a.c_str()), static_cast<double>(std::atoi(b.c_str())) / 100.0);
            else if (game == "mines" && action == "start")
                answer = Wallet::MinesStart(DollarsOf(a), std::atoi(b.c_str()));
            else if (game == "mines" && action == "open")
                answer = Wallet::MinesOpen(std::atoi(a.c_str()), std::atoi(b.c_str()));
            else if (game == "mines" && action == "cash")
                answer = Wallet::MinesCashOut(std::atoi(a.c_str()));

            ReplyJson(client, answer);
        }
        // ── the Market ──
        // xsell/<batch:i,...>: "Sell now" - your items (the "mine" list) at the market price less 15%, into the wallet
        else if (method == "POST" && what == "xsell" && parts.size() > 3)
        {
            const bool russian = Config::menu.language == 1;
            int sold = 0;
            double paid = 0.0;

            for (const char* p = parts[3].c_str(); *p;)
            {
                char* end = nullptr;
                const long batch = std::strtol(p, &end, 10);

                if (end == p || *end != ':')
                    break;

                const char* indexAt = end + 1;
                const long index = std::strtol(indexAt, &end, 10);

                if (end == indexAt)
                    break;

                p = *end == ',' ? end + 1 : end;

                if (batch != it->exploreReady || it->exploreCategory != "mine" || index < 0 || index >= static_cast<long>(it->explore.size()))
                    continue;

                Leem::Offer& offer = it->explore[static_cast<std::size_t>(index)];

                if (offer.itemId == 0 || offer.dollars <= 0.0 || !YourItem(offer.itemId))
                    continue;

                const double value = offer.dollars * Wallet::QUICK_SELL;
                Unboxer::Remove(offer.itemId);
                Wallet::Add(value, (russian ? "Продано сразу: " : "Sold now: ") + offer.name);
                offer.itemId = 0;   // once
                ++sold;
                paid += value;
            }

            nlohmann::json answer = WalletView();
            answer["ok"] = sold > 0;
            answer["sold"] = sold;
            answer["paid"] = paid;
            ReplyJson(client, answer);
        }
        // xlist/<batch>/<index>/<cents>: put one of your items up for sale at your price (bot buyers come)
        else if (method == "POST" && what == "xlist" && parts.size() > 5)
        {
            const int batch = std::atoi(parts[3].c_str());
            const int index = std::atoi(parts[4].c_str());
            bool listed = false;

            if (batch == it->exploreReady && it->exploreCategory == "mine" && index >= 0 && index < static_cast<int>(it->explore.size()))
            {
                const Leem::Offer& offer = it->explore[static_cast<std::size_t>(index)];
                listed = offer.itemId != 0 && YourItem(offer.itemId) &&
                    Wallet::List(offer.itemId, offer.name, offer.rarity, DollarsOf(parts[5]), offer.dollars);
            }

            ReplyJson(client, { { "ok", listed } });
        }
        else if (method == "GET" && what == "listings")
        {
            ReplyJson(client, { { "listings", Wallet::ListingsJson() }, { "wallet", WalletView() } });
        }
        // ── buy orders (the item page) ──
        else if (method == "GET" && what == "orders")
        {
            ReplyJson(client, { { "orders", Wallet::OrdersJson() }, { "wallet", WalletView() } });
        }
        // order/place/<batch>/<tab>/<st 0|1>/<sv 0|1>/<cents each>/<quantity>: from the item page's own info (never the page's names)
        else if (method == "POST" && what == "order" && parts.size() > 3 && parts[3] == "place" && parts.size() > 9)
        {
            const int batch = std::atoi(parts[4].c_str());
            const int tab = std::atoi(parts[5].c_str());
            const bool statTrak = parts[6] == "1";
            const bool souvenir = parts[7] == "1";
            std::string error = Config::menu.language == 1 ? "Страница устарела - откройте предмет снова" : "This page is out of date - open the item again";
            bool placed = false;

            if (ItemCategory(it->exploreCategory) && batch == it->itemBatch && !it->itemInfo.empty())
            {
                const nlohmann::json info = nlohmann::json::parse(it->itemInfo, nullptr, false);
                const nlohmann::json* tabs = info.is_object() && info.contains("tabs") && info["tabs"].is_array() ? &info["tabs"] : nullptr;

                if (tabs && tab >= 0 && tab < static_cast<int>(tabs->size()))
                {
                    const nlohmann::json& t = (*tabs)[static_cast<std::size_t>(tab)];
                    const char* variant = statTrak ? "st" : souvenir ? "sv" : "n";

                    Wallet::BuyOrder order;
                    order.name = t.value(std::string(variant) + "Name", std::string());
                    order.market = t.value(std::string(variant) + "Usd", 0.0);
                    order.rarity = info.value("rarity", std::string("#4b5a69"));
                    order.definition = info.value("def", 0);
                    order.paintKit = info.value("paint", 0);
                    order.rarityTier = info.value("tier", 0);
                    // a knife / gloves stays ★ (3) with StatTrak too; else StatTrak 9, Souvenir 12, plain 4
                    const int baseQuality = info.value("quality", 4);
                    order.quality = baseQuality == 3 ? 3 : statTrak ? 9 : souvenir ? 12 : 4;
                    order.wearMin = t.value("min", 0.0f);
                    order.wearMax = t.value("max", 1.0f);
                    order.statTrak = statTrak;
                    order.souvenir = souvenir;
                    order.each = DollarsOf(parts[8]);
                    order.quantity = std::atoi(parts[9].c_str());

                    if (order.name.empty() || order.market <= 0.0)
                        error = Config::menu.language == 1 ? "Такого предмета на рынке нет" : "That one isn't on the market";
                    else
                        placed = Wallet::PlaceOrder(std::move(order), error);
                }
            }

            nlohmann::json answer = { { "ok", placed }, { "orders", Wallet::OrdersJson() }, { "wallet", WalletView() } };
            if (!placed)
                answer["error"] = error;
            ReplyJson(client, answer);
        }
        else if (method == "POST" && what == "order" && parts.size() > 4 && parts[3] == "cancel")
        {
            const bool ok = Wallet::CancelOrder(std::atoi(parts[4].c_str()));
            ReplyJson(client, { { "ok", ok }, { "orders", Wallet::OrdersJson() }, { "wallet", WalletView() } });
        }
        // listing/<id>/<cancel|accept|decline>
        else if (method == "POST" && what == "listing" && parts.size() > 4)
        {
            const int id = std::atoi(parts[3].c_str());
            bool ok = false;

            if (parts[4] == "cancel")
            {
                ok = Wallet::CancelListing(id);
            }
            else if (parts[4] == "decline")
            {
                ok = Wallet::DeclineOffer(id);
            }
            else if (parts[4] == "accept")
            {
                Wallet::Sale sale;
                ok = Wallet::AcceptOffer(id, sale);

                if (ok)
                    Unboxer::Remove(sale.itemId);
            }

            ReplyJson(client, { { "ok", ok } });
        }
        else if (method == "POST" && what == "goto" && parts.size() > 3)
        {
            if (parts[3] == "inventory")
                g_gotoInventory.store(true, std::memory_order_release);
            else if (parts[3] == "lootline")
                g_openMenu.store(true, std::memory_order_release);

            ReplyText(client, 200, "application/json", "{\"ok\":true}");
        }
        else if (method == "POST" && (what == "buy" || what == "cancel"))
        {
            if (it->state == "pending")
            {
                const bool buy = what == "buy";
                it->state = buy ? "processing" : "cancelled";
                g_results.push_back({ it->order.token, buy });
            }

            ReplyText(client, 200, "application/json", "{\"ok\":true}");
        }
        else
        {
            ReplyText(client, 404, "text/plain", "not found");
        }
    }

    void Serve()
    {
        while (g_running.load(std::memory_order_acquire))
        {
            const SOCKET client = accept(g_listen, nullptr, nullptr);

            if (client == INVALID_SOCKET)
            {
                if (!g_running.load(std::memory_order_acquire))
                    break;

                Sleep(20);
                continue;
            }

            DWORD timeout = 2000;   // a stuck connection can't hold the thread
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
            setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
            Handle(client);
            shutdown(client, SD_BOTH);
            closesocket(client);
        }
    }

    bool Start()
    {
        if (g_running.load(std::memory_order_acquire))
            return true;

        if (!g_wsa)
        {
            WSADATA data{};
            if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
                return false;
            g_wsa = true;
        }

        g_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

        if (g_listen == INVALID_SOCKET)
            return false;

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   // 127.0.0.1: this PC only
        address.sin_port = 0;                                // Windows picks a free port
        int length = sizeof(address);

        if (bind(g_listen, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 || listen(g_listen, 8) != 0 ||
            getsockname(g_listen, reinterpret_cast<sockaddr*>(&address), &length) != 0)
        {
            closesocket(g_listen);
            g_listen = INVALID_SOCKET;
            return false;
        }

        g_port = ntohs(address.sin_port);
        g_running.store(true, std::memory_order_release);
        g_thread = std::thread(Serve);

        char line[96];
        snprintf(line, sizeof(line), "leem: the store page is served on 127.0.0.1:%d (this PC only)", g_port);
        Unboxer::LogLine(line);
        return true;
    }
}

std::string Leem::Show(Order order)
{
    if (!Start())
    {
        Unboxer::LogLine("leem: the store page couldn't start (no local port)");
        return {};
    }

    order.token = NewToken();
    const std::string token = order.token;
    {
        std::lock_guard lock(g_mutex);
        g_orders.push_back({ std::move(order), "pending", "", GetTickCount64() });

        if (g_orders.size() > 8)
            g_orders.erase(g_orders.begin());
    }

    char url[128];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/leem/%s", g_port, token.c_str());
    return url;
}

bool Leem::TakeResult(std::string& token, bool& confirmed)
{
    std::lock_guard lock(g_mutex);

    if (g_results.empty())
        return false;

    token = g_results.front().first;
    confirmed = g_results.front().second;
    g_results.erase(g_results.begin());
    return true;
}

void Leem::Finish(const std::string& token, bool ok, const std::string& message)
{
    std::lock_guard lock(g_mutex);

    for (Stored& stored : g_orders)
    {
        if (stored.order.token == token)
        {
            stored.state = ok ? "done" : "failed";
            stored.message = message;
        }
    }
}

void Leem::Open(const std::string& url)
{
    // the Steam overlay's browser, modal (like a real purchase: it closes with the page); without the overlay, the browser
    using FriendsFn = void*(__cdecl*)();
    using OverlayPageFn = void(__cdecl*)(void* friends, const char* url, int mode);
    using UtilsFn = void*(__cdecl*)();
    using OverlayEnabledFn = bool(__cdecl*)(void* utils);

    const HMODULE steam = GetModuleHandleA("steam_api64.dll");
    const auto friends = steam ? reinterpret_cast<FriendsFn>(GetProcAddress(steam, "SteamAPI_SteamFriends_v018")) : nullptr;
    const auto openPage = steam ? reinterpret_cast<OverlayPageFn>(GetProcAddress(steam, "SteamAPI_ISteamFriends_ActivateGameOverlayToWebPage")) : nullptr;
    const auto utils = steam ? reinterpret_cast<UtilsFn>(GetProcAddress(steam, "SteamAPI_SteamUtils_v010")) : nullptr;
    const auto overlayOn = steam ? reinterpret_cast<OverlayEnabledFn>(GetProcAddress(steam, "SteamAPI_ISteamUtils_IsOverlayEnabled")) : nullptr;

    void* steamFriends = friends ? friends() : nullptr;
    void* steamUtils = utils ? utils() : nullptr;
    const bool overlay = steamFriends && openPage && (!steamUtils || !overlayOn || overlayOn(steamUtils));

    if (overlay)
    {
        constexpr int MODAL = 1;   // k_EActivateGameOverlayToWebPageMode_Modal
        openPage(steamFriends, url.c_str(), MODAL);
        Unboxer::LogLine("leem: the store page opened in the Steam overlay");
        return;
    }

    ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    Unboxer::LogLine("leem: the store page opened in the browser (the Steam overlay is off)");
}

bool Leem::TakeGotoInventory()
{
    return g_gotoInventory.exchange(false, std::memory_order_acq_rel);
}

bool Leem::TakeOpenMenu()
{
    return g_openMenu.exchange(false, std::memory_order_acq_rel);
}

bool Leem::TakeExploreRequest(std::string& token, std::string& category, int& batch, bool& more)
{
    std::lock_guard lock(g_mutex);

    if (g_exploreRequests.empty())
        return false;

    token = g_exploreRequests.front().token;
    category = g_exploreRequests.front().category;
    batch = g_exploreRequests.front().batch;
    more = g_exploreRequests.front().more;
    g_exploreRequests.erase(g_exploreRequests.begin());
    return true;
}

void Leem::SetExplore(const std::string& token, int batch, std::vector<Offer> offers, bool more)
{
    std::lock_guard lock(g_mutex);

    for (Stored& stored : g_orders)
    {
        // an older batch than the one asked for last is dropped (the page has moved on)
        if (stored.order.token != token || batch != stored.exploreBatch)
            continue;

        if (!more || stored.exploreReady != batch)
        {
            stored.explore.clear();
            stored.imageState.clear();
            stored.extras.clear();
            stored.extraBatch = batch;
        }

        for (Offer& offer : offers)
        {
            stored.imageState.push_back(offer.image.empty() ? 0 : 1);
            stored.explore.push_back(std::move(offer));
        }

        stored.exploreReady = batch;
        ++stored.exploreVersion;
        return;
    }
}

void Leem::SetExtraImage(const std::string& token, int batch, const std::string& key, std::vector<std::uint8_t> image)
{
    std::lock_guard lock(g_mutex);

    for (Stored& stored : g_orders)
        if (stored.order.token == token && batch == stored.extraBatch && stored.extras.size() < 2000)
        {
            stored.extras[key] = std::move(image);
            return;
        }
}

void Leem::SetItemInfo(const std::string& token, int batch, std::string json)
{
    std::lock_guard lock(g_mutex);

    for (Stored& stored : g_orders)
        if (stored.order.token == token && batch == stored.exploreBatch)
        {
            stored.itemBatch = batch;
            stored.itemInfo = std::move(json);
            return;
        }
}

void Leem::SetExploreImage(const std::string& token, int batch, int index, std::vector<std::uint8_t> image)
{
    std::lock_guard lock(g_mutex);

    for (Stored& stored : g_orders)
    {
        if (stored.order.token != token || stored.exploreReady != batch || index < 0 || index >= static_cast<int>(stored.explore.size()) ||
            index >= static_cast<int>(stored.imageState.size()))
            continue;

        stored.imageState[index] = image.empty() ? 2 : 1;
        stored.explore[index].image = std::move(image);
        return;
    }
}

bool Leem::TakeExplorePurchase(std::string& token, std::vector<std::pair<int, int>>& picks)
{
    std::lock_guard lock(g_mutex);

    if (g_explorePurchases.empty())
        return false;

    token = g_explorePurchases.front().token;
    picks = std::move(g_explorePurchases.front().picks);
    g_explorePurchases.erase(g_explorePurchases.begin());
    return true;
}

void Leem::FinishExplore(const std::string& token, bool ok, const std::string& message)
{
    std::lock_guard lock(g_mutex);

    for (Stored& stored : g_orders)
    {
        if (stored.order.token == token)
        {
            stored.buyState = ok ? "done" : "failed";
            stored.buyMessage = message;
        }
    }
}

void Leem::Stop()
{
    if (!g_running.exchange(false, std::memory_order_acq_rel))
        return;

    closesocket(g_listen);   // accept() returns: the thread ends
    g_listen = INVALID_SOCKET;

    if (g_thread.joinable())
        g_thread.join();

    std::lock_guard lock(g_mutex);
    g_orders.clear();
    g_results.clear();
    g_exploreRequests.clear();
    g_explorePurchases.clear();
}
