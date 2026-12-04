#pragma once

// p1_001 (GitHub #5): the preprocessed map in memory, as written by tools/generate_sample_map.py or
// tools/osm_export.py (see docs/map-data-format.md). Types only: loading is in MapLoader.hpp,
// height and uv lookups are in MapSampling.hpp.
//
// World space: Z-up and right-handed, x east, y north, z up, in meters. The map is centered on the
// origin and spans [-size.x / 2, size.x / 2] along x and [-size.y / 2, size.y / 2] along y.
// 2D points are (x, y).

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <glm/glm.hpp>

struct HeightField
{
	uint32_t           width  = 0;
	uint32_t           height = 0;
	std::vector<float> heights;   // Meters, row-major, row 0 at the northern edge (y = +size.y / 2).
};

struct BuildingData
{
	std::vector<glm::vec2> footprint;  // Outline in (x, y), any orientation.
	std::vector<uint32_t>  triangles;  // Indices into footprint; empty means "convex, fan-triangulate".
	float                  height = 0.0f;
	glm::vec3              color{ 0.7f };  // Linear RGB (converted from the file's sRGB).
};

struct FoliageArea
{
	std::string            type;     // e.g. "park", "forest"
	std::vector<glm::vec2> polygon;  // Outline in (x, y)
	glm::vec2              boundsMin{ 0.0f };
	glm::vec2              boundsMax{ 0.0f };
};

struct MapData
{
	std::string           name;
	glm::vec2             size{ 0.0f };   // Extent in meters along x and y.
	HeightField           heightField;
	std::filesystem::path albedoPath;
	std::vector<BuildingData> buildings;
	std::vector<FoliageArea>  foliageAreas;
};
