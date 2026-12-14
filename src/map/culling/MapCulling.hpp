#pragma once

// p1_009 (GitHub #13): frustum culling of terrain chunks and buildings on the CPU, before drawing.
// Backface culling is done by the pipelines (CullMode::Back).

#include "map/culling/Frustum.hpp"
#include "map/mesh/BuildingMesh.hpp"
#include "map/mesh/TerrainLod.hpp"
#include "map/mesh/TerrainMesh.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

// A run of indices (terrain) or vertices (buildings) drawn with one call.
struct DrawRange
{
	uint32_t first = 0;
	uint32_t count = 0;
};

struct CullResult
{
	std::vector<DrawRange> ranges;   // The visible items; neighbours in the buffer are merged into one range.
	uint32_t               visible = 0;
	uint32_t               total   = 0;
	uint32_t               drawn   = 0;  // Indices (terrain) or vertices (buildings) in all ranges.

	std::array<uint32_t, terrainLodLevels> perLevel{};  // p1_014: visible terrain chunks per LOD level.
};

// Both refill out, which is meant to be kept between frames so its memory is reused.
void cullTerrainChunks(Frustum const& frustum, std::span<TerrainChunk const> chunks, CullResult& out);
void cullBuildings(Frustum const& frustum, std::span<BuildingDraw const> buildings, CullResult& out);

// p1_014 (GitHub #18): like cullTerrainChunks, but each visible chunk is drawn at the level of detail
// chosen for its distance to the camera. Ranges index into lod.indices.
void cullTerrainLod(Frustum const& frustum, glm::vec3 cameraPosition, std::span<TerrainChunk const> chunks,
                    TerrainLod const& lod, CullResult& out);
