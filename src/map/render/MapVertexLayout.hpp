#pragma once

#include "graphics/gpu/Pipeline.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "map/mesh/BuildingMeshData.hpp"
#include "map/mesh/TerrainMeshData.hpp"

#include <array>
#include <cstddef>

// How the map's vertices are fed to its shaders, like graphics/gpu/VertexLayout for MeshData.
// One interleaved buffer at binding 0 each.

// TerrainVertex: position, normal and uv at locations 0, 1 and 2 (assets/shaders/map/terrain.slang).
inline constexpr std::array<vk::VertexInputBindingDescription, 1> terrainVertexBindings =
{{
	{ .binding = 0, .stride = sizeof(TerrainVertex), .inputRate = vk::VertexInputRate::eVertex }
}};

inline constexpr std::array<vk::VertexInputAttributeDescription, 3> terrainVertexAttributes =
{{
	{ .location = 0, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(TerrainVertex, position) },
	{ .location = 1, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(TerrainVertex, normal) },
	{ .location = 2, .binding = 0, .format = vk::Format::eR32G32Sfloat,    .offset = offsetof(TerrainVertex, uv) }
}};

inline constexpr VertexInput terrainVertexInput =
{
	.bindings   = terrainVertexBindings,
	.attributes = terrainVertexAttributes
};

// BuildingVertex: footprint, baseHeight, roofHeight, color and wallMask at locations 0 to 4
// (assets/shaders/map/building.slang).
inline constexpr std::array<vk::VertexInputBindingDescription, 1> buildingVertexBindings =
{{
	{ .binding = 0, .stride = sizeof(BuildingVertex), .inputRate = vk::VertexInputRate::eVertex }
}};

inline constexpr std::array<vk::VertexInputAttributeDescription, 5> buildingVertexAttributes =
{{
	{ .location = 0, .binding = 0, .format = vk::Format::eR32G32Sfloat,    .offset = offsetof(BuildingVertex, footprint) },
	{ .location = 1, .binding = 0, .format = vk::Format::eR32Sfloat,       .offset = offsetof(BuildingVertex, baseHeight) },
	{ .location = 2, .binding = 0, .format = vk::Format::eR32Sfloat,       .offset = offsetof(BuildingVertex, roofHeight) },
	{ .location = 3, .binding = 0, .format = vk::Format::eR32G32B32Sfloat, .offset = offsetof(BuildingVertex, color) },
	{ .location = 4, .binding = 0, .format = vk::Format::eR32Sfloat,       .offset = offsetof(BuildingVertex, wallMask) }
}};

inline constexpr VertexInput buildingVertexInput =
{
	.bindings   = buildingVertexBindings,
	.attributes = buildingVertexAttributes
};
