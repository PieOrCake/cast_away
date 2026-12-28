#pragma once
#include <condition_variable>
#include <optional>
#include <thread>
#include <cstdint>
#include <unordered_map>
#include <mutex>
#include <chrono>
#include <string>
#include <vector>

struct PriceInfo {
    uint32_t item_id    = 0;
    int      buy_price  = 0;  // highest buy order, copper
    int      sell_price = 0;  // lowest sell listing, copper
    bool     tradeable  = false;
    bool     fetched    = false;
    std::chrono::steady_clock::time_point fetched_at;
};

// Format copper value as "1g 23s 45c" string
std::string FormatCoins(int copper);

class PriceCache {
public:
    void Init();      // starts the background worker
    void Shutdown();  // stops it; call Http::Shutdown() first so it can't block

    // Queue a price lookup. No-op if already fresh, queued or in progress.
    void Request(uint32_t itemId);

    // Returns the cached price, or nullopt if not fetched yet. Never blocks on the network.
    std::optional<PriceInfo> Get(uint32_t itemId) const;

private:
    void Worker();
    void Fetch(const std::vector<uint32_t>& ids);

    using Clock = std::chrono::steady_clock;
    static const int TTL_SECONDS   = 300; // refresh prices after 5 minutes
    static const int RETRY_SECONDS = 60;  // wait after a failed request

    mutable std::mutex      m_mu;
    std::condition_variable m_cv;
    std::thread             m_worker;
    bool                    m_running = false;
    std::vector<uint32_t>   m_queue;
    std::unordered_map<uint32_t, PriceInfo>         m_prices;
    std::unordered_map<uint32_t, Clock::time_point> m_nextRequest; // earliest next lookup per item
};

extern PriceCache g_Prices;
