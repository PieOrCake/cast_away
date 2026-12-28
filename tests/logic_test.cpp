// Checks fish data, regions and day-night logic. No Windows dependencies; build with:
//   g++ -std=c++17 -Isrc tests/logic_test.cpp src/Fish{Data,Rarity,ingRegions}.cpp src/HoleLocations.cpp
#include "FishingRegions.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

static int s_failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); ++s_failures; } } while (0)

int main() {
    // Every fish sits in a known region and collection, with a unique slot
    std::map<uint32_t, int> size;
    for (int i = 0; i < COLLECTION_COUNT; ++i) size[COLLECTION_TABLE[i].achievementId] = COLLECTION_TABLE[i].totalFish;
    std::set<std::pair<uint32_t, int>> slots;
    for (int i = 0; i < FISH_COUNT; ++i) {
        const Fish& f = FISH_TABLE[i];
        const bool regionless = !strcmp(f.map, "World") || !strcmp(f.map, "Saltwater");
        if (!regionless && GetRegionMaps(f.map).empty()) { printf("no maps for %s (%s)\n", f.name, f.map); ++s_failures; }
        CHECK(regionless == (BestMapForRegion(f.map, f.holeType) == 0));
        int lo = 0, hi = 0;
        CHECK(regionless || GetRecommendedPower(f.map, f.holeType, lo, hi));
        CHECK(lo <= hi);
        // A fish that needs a specific hole must have one on the map, except where positions are unknown
        const bool noPositions = !strcmp(f.map, "Castora") || !strcmp(f.map, "Shipwreck Strand") || f.holeType == HoleWater::Nayosian;
        if (!regionless && f.holeType != HoleWater::Any && !noPositions) {
            bool found = false;
            for (int h = 0; h < HOLE_LOCATION_COUNT && !found; ++h)
                found = IsMapInRegion(HOLE_LOCATION_TABLE[h].mapId, f.map) && HoleMatches(f.holeType, HOLE_LOCATION_TABLE[h].water);
            if (!found) { printf("no hole for %s\n", f.name); ++s_failures; }
        }
        if (f.achievementId == 0) continue;
        CHECK(size.count(f.achievementId) && f.bitIndex < size[f.achievementId]);
        CHECK(slots.insert({f.achievementId, f.bitIndex}).second);
    }
    int total = 0;
    for (auto& s : size) total += s.second;
    CHECK((int)slots.size() == total);
    CHECK(GetAvidAchievementId(6068) == 6263);
    CHECK(GetAvidAchievementId(8554) == 0);
    CHECK(GetAvidAchievementId(0) == 0);

    // Regions
    CHECK(IsMapInRegion(23, "Kryta"));               // Kessex Hills
    CHECK(!IsMapInRegion(19, "Kryta"));              // Plains of Ashford
    CHECK(IsMapInRegion(19, "Ascalon"));
    CHECK(!IsMapInRegion(50, "Ruins of Orr"));       // Lion's Arch
    CHECK(IsMapInRegion(1550, "Lowland Shore") && !IsMapInRegion(1554, "Lowland Shore"));
    CHECK(IsMapInRegion(1550, "Saltwater") && IsMapInRegion(1554, "Saltwater"));
    CHECK(IsMapInRegion(1575, "Mistburned Barrens"));
    CHECK(!IsMapInRegion(1526, "Mistburned Barrens"));
    CHECK(IsMapInRegion(1633, "Castora"));
    CHECK(IsMapInRegion(1595, "Saltwater") && !IsMapInRegion(1593, "Saltwater"));
    CHECK(IsMapInRegion(1633, "World") && !IsMapInRegion(350, "World")); // not PvP

    // Hole matching
    CHECK(HoleMatches(HoleWater::River, HoleWater::Lakeriver) && !HoleMatches(HoleWater::Coastal, HoleWater::Lakeriver));
    CHECK(HoleMatches(HoleWater::SaltBrackish, HoleWater::Shore) && !HoleMatches(HoleWater::SaltBrackish, HoleWater::Freshwater));
    CHECK(HoleMatches(HoleWater::Any, HoleWater::Dream) && !HoleMatches(HoleWater::Shore, HoleWater::Offshore));

    // Phases
    const DayCycle &core = CYCLE_CORE, &cantha = CYCLE_CANTHA;
    CHECK(&GetCycleForMap(1442) == &cantha && &GetCycleForMap(1633) == &cantha);
    CHECK(&GetCycleForMap(15) == &core && &GetCycleForMap(1510) == &core && &GetCycleForMap(0) == &core);
    CHECK(PhaseAt(core, 1800) == TimeOfDay::Day && PhaseAt(cantha, 1800) == TimeOfDay::Night);
    CHECK(PhaseAt(core, 5999) == TimeOfDay::Day && PhaseAt(cantha, 5999) == TimeOfDay::Dusk);
    CHECK(PhaseAt(core, 7199) == TimeOfDay::Night && PhaseAt(core, 0) == TimeOfDay::Night);

    // Countdowns must agree with stepping the clock second by second
    const TimeOfDay times[] = { TimeOfDay::Any, TimeOfDay::Dawn, TimeOfDay::Day, TimeOfDay::Dusk, TimeOfDay::Night };
    for (const DayCycle* c : { &core, &cantha }) {
        for (uint32_t s = 0; s < TYRIAN_CYCLE; s += 7) {
            const TimeOfDay now = PhaseAt(*c, s);
            const uint32_t n = SecondsUntilNextPhase(*c, s);
            CHECK(n > 0 && PhaseAt(*c, (s + n) % TYRIAN_CYCLE) == NextPhase(now));
            CHECK(PhaseAt(*c, (s + n - 1) % TYRIAN_CYCLE) == now);
            for (TimeOfDay t : times) {
                const uint32_t w = SecondsUntilCatchable(t, *c, s);
                CHECK(IsCatchableDuring(t, PhaseAt(*c, (s + w) % TYRIAN_CYCLE)));
                if (w > 0) CHECK(!IsCatchableDuring(t, PhaseAt(*c, (s + w - 1) % TYRIAN_CYCLE)));
            }
        }
    }
    CHECK(IsCatchableDuring(TimeOfDay::Day, TimeOfDay::Dusk) && IsCatchableDuring(TimeOfDay::Night, TimeOfDay::Dawn));
    CHECK(!IsCatchableDuring(TimeOfDay::Dawn, TimeOfDay::Day) && !IsCatchableDuring(TimeOfDay::Day, TimeOfDay::Night));

    printf(s_failures ? "%d FAILED\n" : "all passed\n", s_failures);
    return s_failures != 0;
}
