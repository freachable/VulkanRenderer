#pragma once

// Frustum culling of terrain chunks and buildings on the CPU, before drawing.
// Backface culling is done by the pipelines (CullMode::Back).

#include "map/mesh/BuildingMeshData.hpp"
#include "map/mesh/DrawRange.hpp"
#include "map/mesh/TerrainLod.hpp"
#include "map/mesh/TerrainMeshData.hpp"
#include "scene/Frustum.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

struct CullResult
{
	std::vector<DrawRange> ranges;   // The visible items; neighbours in the buffer are merged into one range.
	uint32_t               visible = 0;
	uint32_t               total   = 0;
	uint32_t               drawn   = 0;  // Indices (terrain) or vertices (buildings) in all ranges.

	std::array<uint32_t, terrainLodLevels> perLevel{};  // Visible terrain chunks per LOD level.
};

// All refill out, which is meant to be kept between frames so its memory is reused.
// cullTerrainChunks: ranges index into terrain.indices. cullBuildings: ranges are runs of vertices.
void cullTerrainChunks(Frustum const& frustum, TerrainMeshData const& terrain, CullResult& out);
void cullBuildings(Frustum const& frustum, std::span<BuildingDraw const> buildings, CullResult& out);

// Like cullTerrainChunks, but for the buffers of a TerrainLod: ranges index into lod.indices. Each visible
// chunk is drawn at the level of detail chosen for its distance to the camera, or at level 0 (full detail
// plus skirts) if selectByDistance is false.
void cullTerrainLod(Frustum const& frustum, glm::vec3 cameraPosition, std::span<TerrainChunk const> chunks,
                    TerrainLod const& lod, bool selectByDistance, CullResult& out);
