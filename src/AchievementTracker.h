#pragma once
#include <cstdint>
#include <ctime>
#include <unordered_map>
#include <mutex>
#include <optional>
#include "nexus/Nexus.h"
#include "FishData.h"

struct CollectionState {
    uint8_t  caughtCount = 0;
    uint8_t  totalFish   = 0;
    bool     done        = false;
    bool     caughtBits[64] = {};
};

class AchievementTracker {
public:
    void Init(AddonAPI_t* api);
    void Shutdown();

    // Call from render thread only — safe to call Events_Raise here
    void FlushPendingQuery();

    // Caught at least once, ever.
    bool IsCaught(int fishIdx) const;

    // Caught in the current round of the repeatable "Avid" achievement.
    bool IsCaughtAvid(int fishIdx) const;

    // Snapshot of an achievement's progress (permanent or Avid ID).
    std::optional<CollectionState> GetCollection(uint32_t achievementId) const;

    bool hoarded      = false;
    bool queryPending = false;

private:
    void QueryAllCollections();
    bool HasBit(uint32_t achievementId, uint8_t bit) const;
    static void OnHoardPong(void* args);
    static void OnHoardDataUpdated(void* args);
    static void OnHoardAchResponse(void* args);
    static void OnAlertAchievementCompleted(void* args);

    AddonAPI_t* m_api = nullptr;
    mutable std::mutex m_mu;
    std::unordered_map<uint32_t, CollectionState> m_collections;
    time_t m_lastQueryTime = 0;
    time_t m_retryNotBefore = 0;
};

extern AchievementTracker g_AchTracker;
