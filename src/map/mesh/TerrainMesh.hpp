#pragma once

#include "graphics/vulkan/Vulkan.hpp"
#include "map/data/MapData.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// p1_007 (GitHub #11): terrain mesh, split into chunks for culling.
struct TerrainVertex
{
	glm::vec3 position;
	glm::vec3 normal;
	glm::vec2 uv;   // Into the albedo texture.

	static vk::VertexInputBindingDescription getBindingDescription()
	{
		return { .binding = 0, .stride = sizeof(TerrainVertex), .inputRate = vk::VertexInputRate::eVertex };
	}

	static std::array<vk::VertexInputAttributeDescription, 3> getAttributeDescriptions()
	{
		return
		{
			{
				{ .location = 0, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(TerrainVertex, position) },
				{ .location = 1, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(TerrainVertex, normal) },
				{ .location = 2, .binding = 0, .format = vk::Format::eR32G32Sfloat,    .offset = offsetof(TerrainVertex, uv) }
			}
		};
	}
};

// A square block of grid cells whose indices are contiguous, so it can be culled and drawn on its own.
struct TerrainChunk
{
	uint32_t  firstIndex = 0;
	uint32_t  indexCount = 0;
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
struct TerrainMesh
{
	std::vector<TerrainVertex> vertices;   // Row-major grid: columns west to east, rows north to south.
	std::vector<uint32_t>      indices;
	std::vector<TerrainChunk>  chunks;
	uint32_t                   columns = 0; // Grid vertices per row.
	uint32_t                   rows    = 0;
};

// maxVerticesPerSide caps the grid resolution (the heightmap is resampled if it is larger).
// chunkCells is the chunk edge length in grid cells.
TerrainMesh buildTerrainMesh(MapData const& map, uint32_t maxVerticesPerSide = 513, uint32_t chunkCells = 32);
