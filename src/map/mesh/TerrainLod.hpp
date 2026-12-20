#pragma once

// Terrain level of detail.
// Level k of a chunk uses every 2^k-th grid line, so it has about 1 / 4^k of the triangles. Where two
// chunks of different levels meet, the coarser one skips vertices of the finer one and a crack opens.
// Every chunk edge inside the map therefore gets a skirt, a strip hanging down from the edge, which
// fills the crack. Level 0 is the full terrain mesh plus skirts.

#include "map/mesh/TerrainMeshData.hpp"

#include <array>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

inline constexpr uint32_t terrainLodLevels = 4;  // Steps 1, 2, 4 and 8 grid cells.

struct TerrainLod
{
	std::vector<TerrainVertex> vertices;   // The terrain's vertices, then the lowered skirt copies.
	std::vector<uint32_t>      indices;    // Level-major: every chunk at level 0, then at level 1, ...
	std::vector<std::array<DrawRange, terrainLodLevels>> chunkLevels;  // Per chunk (same order as TerrainMeshData::chunks): its indices per level.
	std::vector<float>         skirtDepths;  // Per chunk: its height range, at least 1 m.
};

TerrainLod buildTerrainLod(TerrainMeshData const& terrain);

// Level 0 up to 2 chunk sizes away from the chunk's box, then one level coarser per doubling of the distance.
uint32_t selectTerrainLodLevel(TerrainChunk const& chunk, glm::vec3 cameraPosition);
