#pragma once

// p1_010 (GitHub #14): frustum culling and LOD selection in a compute shader (assets/shaders/mesh/cull.slang).
// The shader writes one indirect draw command per visible item, so the CPU neither loops over the items nor
// records a draw for each of them. MapCulling is the CPU version with the same rules.

#include "graphics/gpu/Buffer.hpp"
#include "graphics/gpu/Pipeline.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "map/culling/Frustum.hpp"
#include "map/culling/ReadbackBuffer.hpp"
#include "map/mesh/BuildingMesh.hpp"
#include "map/mesh/TerrainLod.hpp"
#include "map/mesh/TerrainMesh.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>

// Written by the shader: the draw counts, plus numbers for the statistics.
struct GpuCullCounts
{
	uint32_t terrainDraws   = 0;
	uint32_t buildingDraws  = 0;
	uint32_t terrainIndices = 0;
	uint32_t padding        = 0;
	std::array<uint32_t, terrainLodLevels> perLevel{};  // Visible terrain chunks per LOD level.
};

static_assert(sizeof(GpuCullCounts) == 32);
static_assert(offsetof(GpuCullCounts, perLevel) == 16);

class GpuCulling
{
public:
	// chunks and lod.chunkLevels have the same order. The spans are copied to the GPU and not kept.
	GpuCulling(VulkanContext const& context, uint32_t framesInFlight, std::span<TerrainChunk const> chunks,
	           TerrainLod const& lod, std::span<BuildingDraw const> buildings);

	GpuCulling(GpuCulling const&) = delete;
	GpuCulling& operator=(GpuCulling const&) = delete;
	GpuCulling(GpuCulling&&) = delete;
	GpuCulling& operator=(GpuCulling&&) = delete;

	// Call outside rendering. The caller makes compute writes visible to indirect draws afterwards
	// (Renderer::draw does it for the whole compute phase). useLod = false draws all chunks at level 0.
	void recordCull(vk::raii::CommandBuffer const& commandBuffer, uint32_t frameIndex, Frustum const& frustum,
	                glm::vec3 cameraPosition, bool useLod);

	// The caller has bound the pipeline, its descriptor sets and the vertex (and index) buffers.
	void drawTerrain(vk::raii::CommandBuffer const& commandBuffer) const;
	void drawBuildings(vk::raii::CommandBuffer const& commandBuffer) const;

	// Counts of the last cull recorded with this frame index. Only valid once that frame's fence was waited
	// for, so call it before recordCull. Empty if there was none yet.
	std::optional<GpuCullCounts> readCounts(uint32_t frameIndex) const;

	// vk::DrawIndexedIndirectCommand[] and vk::DrawIndirectCommand[], for GpuCullCheck.
	vk::Buffer getTerrainCommands() const { return *terrainCommands.getHandle(); }
	vk::Buffer getBuildingCommands() const { return *buildingCommands.getHandle(); }

private:
	uint32_t chunkCount;
	uint32_t buildingCount;

	Buffer terrainItems;
	Buffer terrainCommands;
	Buffer buildingItems;
	Buffer buildingCommands;
	Buffer counts;

	std::vector<ReadbackBuffer> countsReadback;  // One per frame in flight.
	std::vector<bool>           countsWritten;

	// Declared before the pipelines: their layout is created from it.
	vk::raii::DescriptorSetLayout setLayout;
	Pipeline                      terrainPipeline;
	Pipeline                      buildingPipeline;

	// Declared before the set, so the set is destroyed before its pool.
	vk::raii::DescriptorPool descriptorPool;
	vk::raii::DescriptorSet  descriptorSet;
};
