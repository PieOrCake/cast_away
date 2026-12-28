#include "PriceCache.h"
#include "Http.h"
#include <nlohmann/json.hpp>

PriceCache g_Prices;

std::string FormatCoins(int copper) {
    if (copper <= 0) return "0c";
    std::string r;
    int gold   = copper / 10000;
    int silver = (copper % 10000) / 100;
    int cop    = copper % 100;
    if (gold)           r += std::to_string(gold)   + "g ";
    if (silver || gold) r += std::to_string(silver) + "s ";
    r += std::to_string(cop) + "c";
    return r;
}

void PriceCache::Init() {
    std::lock_guard<std::mutex> lk(m_mu);
    if (m_running) return;
    m_running = true;
    m_worker  = std::thread(&PriceCache::Worker, this);
}

void PriceCache::Shutdown() {
    {
        std::lock_guard<std::mutex> lk(m_mu);
        m_running = false;
        m_queue.clear();
    }
    m_cv.notify_all();
    if (m_worker.joinable()) m_worker.join();
}

void PriceCache::Request(uint32_t id) {
    if (id == 0) return;
    {
        std::lock_guard<std::mutex> lk(m_mu);
        const auto now = Clock::now();
        auto it = m_nextRequest.find(id);
        if (it != m_nextRequest.end() && now < it->second) return;
        // Blocks repeat requests while this one is queued; Fetch() sets the real time.
        m_nextRequest[id] = now + std::chrono::seconds(TTL_SECONDS);
        m_queue.push_back(id);
    }
    m_cv.notify_one();
}

std::optional<PriceInfo> PriceCache::Get(uint32_t id) const {
    std::lock_guard<std::mutex> lk(m_mu);
    auto it = m_prices.find(id);
    if (it == m_prices.end()) return std::nullopt;
    return it->second;
}

void PriceCache::Worker() {
    while (true) {
        std::vector<uint32_t> ids;
        {
            std::unique_lock<std::mutex> lk(m_mu);
            m_cv.wait(lk, [this] { return !m_running || !m_queue.empty(); });
            if (!m_running) return;
            ids.swap(m_queue);
        }
        Fetch(ids);
    }
}

void PriceCache::Fetch(const std::vector<uint32_t>& ids) {
    std::string param;
    for (uint32_t id : ids) {
        if (!param.empty()) param += ",";
        param += std::to_string(id);
    }
    const Http::Response resp =
        Http::Get("https://api.guildwars2.com/v2/commerce/prices?ids=" + param);

    // 404 means none of the items can be traded; anything else that isn't OK is
    // a temporary failure.
    bool success = resp.status == 404;
    std::unordered_map<uint32_t, PriceInfo> found;
    if (resp.Ok()) {
        try {
            for (const auto& e : nlohmann::json::parse(resp.body)) {
                PriceInfo info;
                info.item_id   = e.at("id").get<uint32_t>();
                info.tradeable = true;
                if (e.contains("buys"))  info.buy_price  = e["buys"].value("unit_price", 0);
                if (e.contains("sells")) info.sell_price = e["sells"].value("unit_price", 0);
                found[info.item_id] = info;
            }
            success = true;
        } catch (const std::exception&) {}
    }

    std::lock_guard<std::mutex> lk(m_mu);
    const auto now = Clock::now();
    for (uint32_t id : ids) {
        m_nextRequest[id] = now + std::chrono::seconds(success ? TTL_SECONDS : RETRY_SECONDS);
        if (!success) continue;               // keep any older price
        PriceInfo info = found[id];           // default = not tradeable
        info.item_id    = id;
        info.fetched    = true;
        info.fetched_at = now;
        m_prices[id]    = info;
    }
}
