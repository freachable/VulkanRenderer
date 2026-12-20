#pragma once

#include "map/data/MapData.hpp"
#include "map/mesh/DrawRange.hpp"

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// Terrain mesh, split into chunks for culling. Holds no GPU resources;
// map/render/MapVertexLayout describes how TerrainVertex is fed to the shader.
struct TerrainVertex
{
	glm::vec3 position;
	glm::vec3 normal;
	glm::vec2 uv;   // Into the albedo texture.
};

// A square block of grid cells, culled and drawn on its own. Its index range depends on the buffer it is
// drawn from: TerrainMeshData::chunkIndices or TerrainLod::chunkLevels.
struct TerrainChunk
{
	glm::vec3 boundsMin{ 0.0f };
	glm::vec3 boundsMax{ 0.0f };

	// The grid cells it covers: columns [cellX, cellX + cellsWide), rows [cellY, cellY + cellsHigh).
	uint32_t  cellX     = 0;
	uint32_t  cellY     = 0;
	uint32_t  cellsWide = 0;
	uint32_t  cellsHigh = 0;
};

// One regular grid over the whole map, displaced along z by the heightmap. Triangles are counter-clockwise
// seen from above (+z).
struct TerrainMeshData
{
	std::vector<TerrainVertex> vertices;   // Row-major grid: columns west to east, rows north to south.
	std::vector<uint32_t>      indices;
	std::vector<TerrainChunk>  chunks;
	std::vector<DrawRange>     chunkIndices; // Per chunk, same order: its contiguous run in indices.
	uint32_t                   columns = 0; // Grid vertices per row.
	uint32_t                   rows    = 0;
};

// maxVerticesPerSide caps the grid resolution (the heightmap is resampled if it is larger).
// chunkCells is the chunk edge length in grid cells.
TerrainMeshData buildTerrainMesh(MapData const& map, uint32_t maxVerticesPerSide = 513, uint32_t chunkCells = 32);
