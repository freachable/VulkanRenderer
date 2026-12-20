#pragma once

// p1_005 (GitHub #9): draws the map in the renderer's opaque phase, like demo/DemoMeshRenderer.
// p1_007: terrain with the albedo texture and sun lighting. p1_008: buildings extruded by the
// geometry shader. p1_009: terrain chunks and buildings are frustum culled on the CPU each frame.
// p1_014: each terrain chunk is drawn at a level of detail chosen by its distance (VR_LOD=0 turns it off).
// p1_010: culling runs in a compute shader that writes indirect draws. VR_CULL=cpu selects the CPU culling,
// VR_TIMING=1 prints CPU and GPU times every second to compare the two.

#include "graphics/gpu/Buffer.hpp"
#include "graphics/gpu/Pipeline.hpp"
#include "graphics/gpu/Texture.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "map/MapScene.hpp"
#include "map/culling/Frustum.hpp"
#include "map/culling/GpuCulling.hpp"
#include "map/culling/MapCulling.hpp"
#include "map/mesh/TerrainLod.hpp"
#include "map/render/GpuTimer.hpp"
#include "scene/Camera.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

#include <glm/glm.hpp>

class MapRenderer
{
public:
	// assets/maps/<VR_MAP> if the environment variable VR_MAP is set, else assets/maps/sample.
	static std::filesystem::path defaultMapDirectory();

	// Loads the map and uploads terrain, buildings and the albedo texture. Throws on a bad map.
	MapRenderer(VulkanContext const& context, FeatureSetup const& setup, std::filesystem::path const& mapDirectory);

	MapRenderer(MapRenderer const&) = delete;
	MapRenderer& operator=(MapRenderer const&) = delete;
	MapRenderer(MapRenderer&&) = delete;
	MapRenderer& operator=(MapRenderer&&) = delete;

	// Puts the camera above the map's south-west corner, looking at its center, with speed and
	// clip planes that fit the map's size.
	void placeCamera(Camera& camera) const;

	// Once per frame, before rendering starts: culls the map on the GPU. Always call it, also with VR_CULL=cpu.
	void recordCompute(FeatureFrame const& frame);

	void recordOpaque(FeatureFrame const& frame);

private:
	MapRenderer(VulkanContext const& context, FeatureSetup const& setup, MapScene const& scene);

	// What is drawn, for the console. The GPU's numbers are framesInFlight frames old.
	struct CullStats
	{
		uint32_t chunks        = 0;
		uint32_t chunkDraws    = 0;
		uint32_t triangles     = 0;
		uint32_t buildings     = 0;
		uint32_t buildingDraws = 0;
		std::array<uint32_t, terrainLodLevels> perLevel{};

		bool operator==(CullStats const&) const = default;
	};

	// Sums since the last print, in milliseconds.
	struct Timings
	{
		double   cpu     = 0.0;  // Culling and recording the map's draws.
		double   gpuCull = 0.0;
		double   gpuDraw = 0.0;
		uint32_t frames  = 0;
	};

	void cullOnCpu(FeatureFrame const& frame);
	void drawTerrain(vk::raii::CommandBuffer const& commandBuffer) const;
	void drawBuildings(vk::raii::CommandBuffer const& commandBuffer) const;
	void printCullStats(CullStats const& stats);
	void printTimings();

	// Declared before the pipelines: the terrain pipeline layout is created from it.
	vk::raii::DescriptorSetLayout albedoSetLayout; // set 1 of the terrain pipeline

	Pipeline terrainPipeline;
	Pipeline buildingPipeline;

	// Declared before the terrain buffers: they are filled from it. Only its ranges are kept afterwards.
	TerrainLod                terrainLod;
	Buffer                    terrainVertices;
	Buffer                    terrainIndices;
	std::vector<TerrainChunk> terrainChunks;       // Bounds for culling and LOD selection.
	std::vector<TerrainChunk> terrainChunksFull;   // The same, with the index ranges of level 0 (LOD off).
	bool                      useLod = true;

	std::optional<Buffer>     buildingVertices; // Empty for a map without buildings.
	std::vector<BuildingDraw> buildingDraws;

	GpuCulling gpuCulling;  // p1_010. Declared after the chunks, LOD and buildings it is built from.
	GpuTimer   gpuTimer;
	bool       useGpuCulling = true;
	bool       showTimings   = false;

	Texture           albedo;
	vk::raii::Sampler albedoSampler;

	// Declared before the set, so the set is destroyed before its pool.
	vk::raii::DescriptorPool descriptorPool;
	vk::raii::DescriptorSet  albedoSet;

	glm::vec2 mapSize;
	float     maxHeight;

	// Results of the CPU culling, reused every frame.
	CullResult terrainCull;
	CullResult buildingCull;

	std::optional<CullStats>              printedStats;
	std::chrono::steady_clock::time_point lastStatsPrint{};
	Timings                               timings;
	std::chrono::steady_clock::time_point lastTimingsPrint{};
};
