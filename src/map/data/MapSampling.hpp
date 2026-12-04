#pragma once

// p1_001 (GitHub #5), p1_006: lookups in the map's images by world position.

#include "map/data/MapData.hpp"

#include <glm/glm.hpp>

// World (x, y) to [0, 1]^2 texture coordinates of the heightmap and albedo
// (v = 0 at the northern edge, since image row 0 is north).
glm::vec2 mapWorldToUv(MapData const& map, glm::vec2 xy);

// Bilinearly interpolated terrain height in meters; positions outside the map are clamped to its edge.
float sampleTerrainHeight(MapData const& map, glm::vec2 xy);
