#pragma once
#include <cstdint>
#include <vector>
#include "FishData.h"

// Which game maps make up each fishing region (Fish::map), and which maps use
// the Cantha/Castora day-night cycle. Map IDs are from /v2/maps; the region
// groupings follow the wiki's "Recommended Fishing Power" table.

// Maps in a named region. Empty for "World" and "Saltwater", which are not tied
// to specific maps, and for unknown names.
const std::vector<uint32_t>& GetRegionMaps(const char* region);

// True if fish from `region` can be caught on `mapId`.
bool IsMapInRegion(uint32_t mapId, const char* region);

// True if the map belongs to any fishing region.
bool IsFishingMap(uint32_t mapId);

// Every map that belongs to a fishing region, without duplicates.
const std::vector<uint32_t>& GetAllFishingMaps();

// The region map with the most holes of type `want`. Falls back to the region's
// first map; 0 if the region has no specific maps.
uint32_t BestMapForRegion(const char* region, HoleWater want);

// Day-night cycle in effect on a map.
const DayCycle& GetCycleForMap(uint32_t mapId);

// Day-night cycle that governs a fish. Fish that are not tied to a region
// follow the player's current map.
const DayCycle& GetCycleForFish(const Fish& f, uint32_t playerMapId);
