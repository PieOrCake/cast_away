#pragma once
#include <cstdint>
#include "HoleLocations.h"
#include <ctime>

// Bait types — index 0 = Any (no special bait)
enum class BaitType : uint8_t {
    Any         = 0,
    BorrowedBait= 1,
    FishEgg     = 2,
    FreshwaterMinnow = 3,
    GlowWorm    = 4,
    HaijuMinnow = 5,
    LavaBeetle  = 6,
    Leech       = 7,
    LightningBug= 8,
    Mackerel    = 9,
    Nightcrawler= 10,
    RamsHornSnail= 11,
    Sardine     = 12,
    Scorpion    = 13,
    Shrimpling  = 14,
    SparkflyLarva= 15,
};

enum class TimeOfDay : uint8_t {
    Any   = 0,
    Dawn  = 1,  // covers Dusk/Dawn
    Day   = 2,
    Dusk  = 3,
    Night = 4,
};

enum class WaterType : uint8_t {
    Freshwater = 0,
    Saltwater  = 1,
    Special    = 2,
};

struct Fish {
    const char* name;
    const char* map;           // GW2 region name
    const char* region;        // Expansion label
    BaitType    bait;
    TimeOfDay   time;
    WaterType   water;
    const char* collection;    // Achievement collection name
    uint32_t    achievementId; // 0 = TBD (Task 10)
    uint8_t     bitIndex;      // 0 = TBD (Task 10)
    uint32_t    itemId;        // GW2 item ID (0 if unknown)
    const char* iconUrl;       // render.guildwars2.com URL
    uint32_t    filletItemId;  // 0 if none
    const char* filletName;    // nullptr if none
    const char* filletIconUrl; // nullptr if none
    const char* masteryRequired; // nullptr if none
    const char* wikiSlug;
    HoleWater   holeType = HoleWater::Any;
};

struct Waypoint {
    const char* name;
    const char* chatLink;
    float       cont_x;
    float       cont_y;
};

struct FishingHole {
    const char* name;
    const char* map;
    uint32_t    mapId;
    float       game_x;
    float       game_z;
    uint16_t    waypointIdx;
    uint16_t    fishIds[16];
    uint8_t     fishCount;
};

struct FishingCollection {
    const char* name;
    uint32_t    achievementId;     // permanent "catch each fish once" achievement
    uint32_t    avidAchievementId; // repeatable "Avid" version, same bit order (0 = none)
    uint8_t     totalFish;
    const char* iconUrl;
};

extern const char*             BAIT_NAMES[];
extern const int               BAIT_COUNT;
extern const Fish              FISH_TABLE[];
extern const int               FISH_COUNT;
extern const Waypoint          WAYPOINT_TABLE[];
extern const int               WAYPOINT_COUNT;
extern const FishingHole       HOLE_TABLE[];
extern const int               HOLE_COUNT;
extern const FishingCollection COLLECTION_TABLE[];
extern const int               COLLECTION_COUNT;

const char* GetFishRarity(uint32_t itemId);

// Repeatable "Avid" achievement matching a collection achievement, 0 if none.
uint32_t GetAvidAchievementId(uint32_t achievementId);

// Recommended fishing power for a fish given its region (Fish.map) and holeType;
// HoleWater::Any gives the open-water value. lo < hi if it varies within the
// region. Returns false if unknown.
bool GetRecommendedPower(const char* fishMap, HoleWater holeType, int& lo, int& hi);

struct BaitInfo {
    uint32_t    itemId;
    const char* iconUrl;
};
// Returns icon/item info for a bait type, or nullptr for Any/BorrowedBait.
const BaitInfo* GetBaitInfo(BaitType b);

struct BonusItem {
    uint32_t    itemId;
    const char* name;
    const char* iconUrl;
    bool        isChance; // true = chance drop, false = guaranteed
};

// Returns count of bonus drops for a fish (keyed by fish itemId).
int GetBonusItemCount(uint32_t fishItemId);
// Returns bonus drop at given index, or nullptr if out of range.
const BonusItem* GetBonusItem(uint32_t fishItemId, int index = 0);

inline const char* TimeOfDayName(TimeOfDay t) {
    switch (t) {
        case TimeOfDay::Dawn:  return "Dawn";
        case TimeOfDay::Day:   return "Day";
        case TimeOfDay::Dusk:  return "Dusk";
        case TimeOfDay::Night: return "Night";
        default:               return "Any";
    }
}

inline const char* WaterTypeName(WaterType w) {
    switch (w) {
        case WaterType::Saltwater:  return "Saltwater";
        case WaterType::Special:    return "Special";
        default:                    return "Freshwater";
    }
}

// Label for a fish's time requirement. Dawn/Dusk fish bite in both twilights.
inline const char* FishTimeName(TimeOfDay t) {
    return (t == TimeOfDay::Dawn || t == TimeOfDay::Dusk) ? "Dawn/Dusk" : TimeOfDayName(t);
}

// GW2 day-night cycle: 7200 sec (120 min). UTC 00:00 = Tyrian 00:00.
// 1 Tyrian hour = 300 real seconds = 5 real minutes.
static const uint32_t TYRIAN_CYCLE = 7200;

// Phase start times in seconds since Tyrian midnight. Night wraps past midnight.
struct DayCycle {
    uint32_t dawn, day, dusk, night;
};

// Most of the world: dawn 05:00, day 06:00, dusk 20:00, night 21:00.
inline constexpr DayCycle CYCLE_CORE   = { 1500, 1800, 6000, 6300 };
// Cantha and Castora: dawn 07:00, day 08:00, dusk 19:00, night 20:00.
inline constexpr DayCycle CYCLE_CANTHA = { 2100, 2400, 5700, 6000 };

inline uint32_t GetTyrianSeconds() {
    return (uint32_t)(time(nullptr) % TYRIAN_CYCLE);
}

// Tyrian clock hour (0..24).
inline float GetTyrianHour() {
    return (float)GetTyrianSeconds() / 300.0f;
}

// All functions below take `s`, the seconds since Tyrian midnight.

inline TimeOfDay PhaseAt(const DayCycle& c, uint32_t s) {
    if (s < c.dawn)  return TimeOfDay::Night;
    if (s < c.day)   return TimeOfDay::Dawn;
    if (s < c.dusk)  return TimeOfDay::Day;
    if (s < c.night) return TimeOfDay::Dusk;
    return TimeOfDay::Night;
}

inline TimeOfDay NextPhase(TimeOfDay t) {
    switch (t) {
        case TimeOfDay::Night: return TimeOfDay::Dawn;
        case TimeOfDay::Dawn:  return TimeOfDay::Day;
        case TimeOfDay::Day:   return TimeOfDay::Dusk;
        default:               return TimeOfDay::Night;
    }
}

// Seconds from `s` until the clock next reads `target` (0 if it reads it now).
inline uint32_t SecondsUntilClock(uint32_t s, uint32_t target) {
    return (target + TYRIAN_CYCLE - s) % TYRIAN_CYCLE;
}

inline uint32_t SecondsUntilNextPhase(const DayCycle& c, uint32_t s) {
    switch (PhaseAt(c, s)) {
        case TimeOfDay::Dawn: return c.day - s;
        case TimeOfDay::Day:  return c.dusk - s;
        case TimeOfDay::Dusk: return c.night - s;
        default:              return SecondsUntilClock(s, c.dawn);
    }
}

// Fishing counts dawn and dusk as both day and night, so day fish and night
// fish also bite in twilight.
inline bool IsCatchableDuring(TimeOfDay fishTime, TimeOfDay phase) {
    if (fishTime == TimeOfDay::Any) return true;
    if (phase == TimeOfDay::Dawn || phase == TimeOfDay::Dusk) return true;
    return fishTime == phase;
}

// Seconds until a fish can next be caught; 0 if it can be caught right now.
inline uint32_t SecondsUntilCatchable(TimeOfDay fishTime, const DayCycle& c, uint32_t s) {
    if (IsCatchableDuring(fishTime, PhaseAt(c, s))) return 0;
    const uint32_t toDawn = SecondsUntilClock(s, c.dawn);
    const uint32_t toDusk = SecondsUntilClock(s, c.dusk);
    return toDawn < toDusk ? toDawn : toDusk;
}

#define CAST_AWAY_ADDON_NAME "Cast Away"
