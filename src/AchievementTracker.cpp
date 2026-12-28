#include "AchievementTracker.h"
#include "../include/HoardAndSeekAPI.h"
#include <cstring>

AchievementTracker g_AchTracker;

#define EV_CAST_AWAY_ACH_RESPONSE "EV_CAST_AWAY_ACH_RESPONSE"
#define EV_ALERT_ACHIEVEMENT_COMPLETED "EV_ALERT:AchievementCompleted"

struct AlertAchPayload {
    unsigned int ID;
};

static void MarkAllCaught(CollectionState& st) {
    for (int b = 0; b < st.totalFish && b < 64; b++) st.caughtBits[b] = true;
}

// ---------------------------------------------------------------------------
// Init / Shutdown
// ---------------------------------------------------------------------------

void AchievementTracker::Init(AddonAPI_t* api) {
    m_api = api;

    // Seed collections from COLLECTION_TABLE
    {
        std::lock_guard<std::mutex> lk(m_mu);
        for (int i = 0; i < COLLECTION_COUNT; i++) {
            const FishingCollection& c = COLLECTION_TABLE[i];
            for (uint32_t id : { c.achievementId, c.avidAchievementId }) {
                if (id == 0) continue;
                CollectionState st;
                st.totalFish      = c.totalFish;
                m_collections[id] = st;
            }
        }
    }

    api->Events_Subscribe(EV_HOARD_PONG,                   OnHoardPong);
    api->Events_Subscribe(EV_HOARD_DATA_UPDATED,           OnHoardDataUpdated);
    api->Events_Subscribe(EV_CAST_AWAY_ACH_RESPONSE,       OnHoardAchResponse);
    api->Events_Subscribe(EV_ALERT_ACHIEVEMENT_COMPLETED,  OnAlertAchievementCompleted);

    // Ping H&S — if it's loaded it will reply with EV_HOARD_PONG
    api->Events_Raise(EV_HOARD_PING, nullptr);
}

void AchievementTracker::Shutdown() {
    if (!m_api) return;
    m_api->Events_Unsubscribe(EV_HOARD_PONG,                  OnHoardPong);
    m_api->Events_Unsubscribe(EV_HOARD_DATA_UPDATED,          OnHoardDataUpdated);
    m_api->Events_Unsubscribe(EV_CAST_AWAY_ACH_RESPONSE,      OnHoardAchResponse);
    m_api->Events_Unsubscribe(EV_ALERT_ACHIEVEMENT_COMPLETED, OnAlertAchievementCompleted);
    m_api = nullptr;
}

// ---------------------------------------------------------------------------
// FlushPendingQuery — call from render thread only
// ---------------------------------------------------------------------------

void AchievementTracker::FlushPendingQuery() {
    time_t now = time(nullptr);

    // Honour H&S BUSY backoff (v4 rate-limiter advice)
    if (m_retryNotBefore != 0 && now < m_retryNotBefore) return;

    // Periodic re-poll: re-query every 10 minutes while H&S is active
    if (hoarded && !queryPending) {
        if (m_lastQueryTime == 0 || now - m_lastQueryTime >= 600)
            queryPending = true;
    }

    if (!queryPending) return;
    queryPending = false;
    m_lastQueryTime = now;
    m_retryNotBefore = 0;
    QueryAllCollections();
}

// ---------------------------------------------------------------------------
// IsCaught
// ---------------------------------------------------------------------------

bool AchievementTracker::HasBit(uint32_t achievementId, uint8_t bit) const {
    if (achievementId == 0 || bit >= 64) return false;
    std::lock_guard<std::mutex> lk(m_mu);
    auto it = m_collections.find(achievementId);
    return it != m_collections.end() && it->second.caughtBits[bit];
}

bool AchievementTracker::IsCaught(int fishIdx) const {
    if (fishIdx < 0 || fishIdx >= FISH_COUNT) return false;
    const Fish& f = FISH_TABLE[fishIdx];
    return HasBit(f.achievementId, f.bitIndex);
}

bool AchievementTracker::IsCaughtAvid(int fishIdx) const {
    if (fishIdx < 0 || fishIdx >= FISH_COUNT) return false;
    const Fish& f = FISH_TABLE[fishIdx];
    return HasBit(GetAvidAchievementId(f.achievementId), f.bitIndex);
}

std::optional<CollectionState> AchievementTracker::GetCollection(uint32_t achievementId) const {
    std::lock_guard<std::mutex> lk(m_mu);
    auto it = m_collections.find(achievementId);
    if (it == m_collections.end()) return std::nullopt;
    return it->second;
}

// ---------------------------------------------------------------------------
// QueryAllCollections — must NOT be holding m_mu when called
// ---------------------------------------------------------------------------

void AchievementTracker::QueryAllCollections() {
    if (!m_api) return;

    HoardQueryAchievementRequest req{};
    req.api_version = HOARD_API_VERSION;
    strncpy(req.requester, "Cast Away", sizeof(req.requester) - 1);
    strncpy(req.response_event, EV_CAST_AWAY_ACH_RESPONSE, sizeof(req.response_event) - 1);
    req.id_count = 0;

    // Collect all non-zero achievement IDs
    for (int i = 0; i < COLLECTION_COUNT; i++) {
        const FishingCollection& c = COLLECTION_TABLE[i];
        for (uint32_t id : { c.achievementId, c.avidAchievementId })
            if (id != 0 && req.id_count < 200) req.ids[req.id_count++] = id;
    }

    if (req.id_count == 0) return;

    // Network-served query: H&S v4 dispatches the response on a worker thread.
    // Do NOT hold m_mu here — and OnHoardAchResponse must acquire its own lock.
    m_api->Events_Raise(EV_HOARD_QUERY_ACHIEVEMENT, &req);
}

// ---------------------------------------------------------------------------
// Event handlers
// ---------------------------------------------------------------------------

void AchievementTracker::OnHoardPong(void* args) {
    if (!args) return;
    auto* pong = static_cast<HoardPongPayload*>(args);
    g_AchTracker.hoarded = true;
    if (pong->has_data) {
        g_AchTracker.queryPending = true;
    }
}

void AchievementTracker::OnHoardDataUpdated(void* args) {
    (void)args;
    g_AchTracker.hoarded      = true;
    g_AchTracker.queryPending = true;
}

void AchievementTracker::OnHoardAchResponse(void* args) {
    if (!args) return;
    auto* resp = static_cast<HoardQueryAchievementResponse*>(args);

    if (resp->status == HOARD_STATUS_BUSY) {
        // Rate-limiter pushback — schedule a retry honouring the suggested wait
        uint32_t ms = resp->retry_after_ms;
        time_t wait = (ms == 0) ? 5 : (time_t)((ms + 999) / 1000);
        g_AchTracker.m_retryNotBefore = time(nullptr) + wait;
        g_AchTracker.queryPending = true;
        delete resp;
        return;
    }

    if (resp->status != HOARD_STATUS_OK) {
        delete resp;
        return;
    }

    {
        std::lock_guard<std::mutex> lk(g_AchTracker.m_mu);
        for (uint32_t i = 0; i < resp->entry_count; i++) {
            const HoardAchievementEntry& e = resp->entries[i];
            auto it = g_AchTracker.m_collections.find(e.id);
            if (it == g_AchTracker.m_collections.end()) continue;

            CollectionState& st = it->second;
            memset(st.caughtBits, 0, sizeof(st.caughtBits));
            for (uint32_t b = 0; b < e.bit_count && b < 64; b++)
                if (e.bits[b] < 64) st.caughtBits[e.bits[b]] = true;

            // The API leaves the bits out once an achievement is complete. Repeatable
            // ones can stay "done" after restarting, so partial progress wins.
            const bool restarted = e.max > 0 && e.current >= 0 && e.current < e.max;
            if (e.done && e.bit_count == 0 && !restarted) MarkAllCaught(st);

            st.caughtCount = 0;
            for (bool caught : st.caughtBits)
                if (caught) st.caughtCount++;
            st.done = st.totalFish > 0 && st.caughtCount >= st.totalFish;
        }
    }

    delete resp;
}

void AchievementTracker::OnAlertAchievementCompleted(void* args) {
    if (!args) return;
    auto* payload = static_cast<AlertAchPayload*>(args);

    std::lock_guard<std::mutex> lk(g_AchTracker.m_mu);
    auto it = g_AchTracker.m_collections.find(payload->ID);
    if (it == g_AchTracker.m_collections.end()) return;

    // The event fires when the whole collection is finished, not per fish.
    CollectionState& st = it->second;
    MarkAllCaught(st);
    st.caughtCount = st.totalFish;
    st.done        = true;
    // Do NOT re-query — the API won't reflect the change immediately
}
