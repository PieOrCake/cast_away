#include "FishingRegions.h"
#include <algorithm>
#include <cstring>

namespace {

struct Region {
    const char*           name;
    std::vector<uint32_t> maps;
};

const std::vector<Region>& Regions() {
    static const std::vector<Region> regions = {
        // Queensdale, Harathi Hinterlands, Divinity's Reach, Kessex Hills, Gendarran Fields,
        // Lion's Arch, Bloodtide Coast, Southsun Cove, Lake Doric
        { "Kryta", { 15, 17, 18, 23, 24, 50, 73, 873, 1185 } },
        // Plains of Ashford, Blazeridge Steppes, Fields of Ruin, Fireheart Rise, Iron Marches,
        // Diessa Plateau, Black Citadel, Grothmar Valley
        { "Ascalon", { 19, 20, 21, 22, 25, 32, 218, 1330 } },
        // Dredgehaunt Cliffs, Lornar's Pass, Wayfarer Foothills, Timberline Falls, Frostgorge Sound,
        // Snowden Drifts, Hoelbrak, Bitterfrost Frontier, Thunderhead Peaks, Bjora Marches,
        // Drizzlewood Coast
        { "Shiverpeak Mountains", { 26, 27, 28, 29, 30, 31, 326, 1178, 1310, 1343, 1371 } },
        // Caledon Forest, Metrica Province, Mount Maelstrom, Sparkfly Fen, Brisban Wildlands,
        // The Grove, Rata Sum, Labyrinthine Cliffs, Dry Top, The Silverwastes, Dragon's Stand,
        // Verdant Brink (x2), Auric Basin, Tangled Depths, Gilded Hollow, Lost Precipice,
        // Bloodstone Fen
        { "Maguuma Jungle", { 34, 35, 39, 53, 54, 91, 139, 922, 988, 1015, 1041, 1042, 1052,
                              1043, 1045, 1121, 1124, 1165 } },
        // Straits of Devastation, Cursed Shore, Malchor's Leap, Siren's Landing
        { "Ruins of Orr", { 51, 62, 65, 1203 } },
        // Crystal Oasis, Desert Highlands, The Desolation, Elon Riverlands, Windswept Haven,
        // Domain of Vabbi, Domain of Kourna, Jahai Bluffs
        { "Crystal Desert", { 1210, 1211, 1226, 1228, 1232, 1248, 1288, 1301 } },
        // Domain of Istan, Sandswept Isles, Dragonfall
        { "Desert Isles", { 1263, 1271, 1317 } },
        // Ember Bay, Draconis Mons
        { "Ring of Fire", { 1175, 1195 } },
        { "Seitung Province", { 1442 } },
        { "New Kaineng City", { 1438 } },
        // The Echovald Wilds, Arborstone
        { "The Echovald Wilds", { 1452, 1428 } },
        // Dragon's End, Gyala Delve
        { "Dragon's End", { 1422, 1490 } },
        // Skywatch Archipelago, The Wizard's Tower, Amnytas, Inner Nayos
        { "Horn of Maguuma", { 1510, 1509, 1517, 1526 } },
        // Lowland Shore, Janthir Syntri
        { "Janthir", { 1550, 1554 } },
        { "Mistburned Barrens", { 1575 } },
        // Shipwreck Strand, Starlit Weald, Eternity's Garden, Leyspring Hollows
        { "Castora", { 1595, 1593, 1622, 1633 } },
        { "Shipwreck Strand", { 1595 } },
        { "Starlit Weald", { 1593 } },
    };
    return regions;
}

// Regions on the Cantha/Castora cycle.
const char* const CANTHA_CYCLE_REGIONS[] = {
    "Seitung Province", "New Kaineng City", "The Echovald Wilds", "Dragon's End",
    "Castora", "Shipwreck Strand", "Starlit Weald",
};

bool Contains(const std::vector<uint32_t>& v, uint32_t id) {
    return std::find(v.begin(), v.end(), id) != v.end();
}

bool IsRegionless(const char* region) {
    return strcmp(region, "World") == 0 || strcmp(region, "Saltwater") == 0;
}

// Maps with saltwater fishing: any map with a known saltwater-type hole, plus
// newer maps (Lowland Shore, Janthir Syntri, Shipwreck Strand) whose holes are
// not in HOLE_LOCATION_TABLE yet.
const std::vector<uint32_t>& SaltwaterMaps() {
    static const std::vector<uint32_t> maps = [] {
        std::vector<uint32_t> out = { 1550, 1554, 1595 };
        for (int i = 0; i < HOLE_LOCATION_COUNT; ++i) {
            const HoleLocation& h = HOLE_LOCATION_TABLE[i];
            const bool salt = h.water == HoleWater::Saltwater || h.water == HoleWater::Coastal ||
                              h.water == HoleWater::Offshore  || h.water == HoleWater::Shore;
            if (salt && !Contains(out, h.mapId)) out.push_back(h.mapId);
        }
        return out;
    }();
    return maps;
}

} // namespace

const std::vector<uint32_t>& GetRegionMaps(const char* region) {
    static const std::vector<uint32_t> none;
    if (!region) return none;
    for (const Region& r : Regions())
        if (strcmp(r.name, region) == 0) return r.maps;
    return none;
}

const std::vector<uint32_t>& GetAllFishingMaps() {
    static const std::vector<uint32_t> all = [] {
        std::vector<uint32_t> out;
        for (const Region& r : Regions())
            for (uint32_t id : r.maps)
                if (!Contains(out, id)) out.push_back(id);
        return out;
    }();
    return all;
}

bool IsFishingMap(uint32_t mapId) {
    return Contains(GetAllFishingMaps(), mapId);
}

bool IsMapInRegion(uint32_t mapId, const char* region) {
    if (!region || mapId == 0) return false;
    if (strcmp(region, "World") == 0)     return IsFishingMap(mapId);
    if (strcmp(region, "Saltwater") == 0) return Contains(SaltwaterMaps(), mapId);
    return Contains(GetRegionMaps(region), mapId);
}

uint32_t BestMapForRegion(const char* region, HoleWater want) {
    const std::vector<uint32_t>& maps = GetRegionMaps(region);
    uint32_t best      = maps.empty() ? 0 : maps.front();
    int      bestCount = 0;
    for (uint32_t id : maps) {
        int count = 0;
        for (int i = 0; i < HOLE_LOCATION_COUNT; ++i) {
            const HoleLocation& h = HOLE_LOCATION_TABLE[i];
            if (h.mapId == id && (want == HoleWater::Any || h.water == want)) ++count;
        }
        if (count > bestCount) { bestCount = count; best = id; }
    }
    return best;
}

const DayCycle& GetCycleForMap(uint32_t mapId) {
    for (const char* region : CANTHA_CYCLE_REGIONS)
        if (Contains(GetRegionMaps(region), mapId)) return CYCLE_CANTHA;
    return CYCLE_CORE;
}

const DayCycle& GetCycleForFish(const Fish& f, uint32_t playerMapId) {
    if (!f.map || IsRegionless(f.map)) return GetCycleForMap(playerMapId);
    for (const char* region : CANTHA_CYCLE_REGIONS)
        if (strcmp(region, f.map) == 0) return CYCLE_CANTHA;
    return CYCLE_CORE;
}
