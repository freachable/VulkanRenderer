#pragma once

// p1_005 (GitHub #9): draws the map in the renderer's opaque phase, like demo/DemoMeshRenderer.
// p1_007: terrain with the albedo texture and sun lighting. p1_008: buildings extruded by the
// geometry shader. p1_009: terrain chunks and buildings are frustum culled on the CPU each frame.
// p1_014: each terrain chunk is drawn at a level of detail chosen by its distance (VR_LOD=0 turns it off).

#include "graphics/gpu/Buffer.hpp"
#include "graphics/gpu/Pipeline.hpp"
#include "graphics/gpu/Texture.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "map/MapScene.hpp"
#include "map/culling/MapCulling.hpp"
#include "map/mesh/TerrainLod.hpp"
#include "scene/Camera.hpp"

#include <chrono>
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

	void recordOpaque(FeatureFrame const& frame);

private:
	MapRenderer(VulkanContext const& context, FeatureSetup const& setup, MapScene const& scene);

	void printCullStats();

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

	Texture           albedo;
	vk::raii::Sampler albedoSampler;

	// Declared before the set, so the set is destroyed before its pool.
	vk::raii::DescriptorPool descriptorPool;
	vk::raii::DescriptorSet  albedoSet;

	glm::vec2 mapSize;
	float     maxHeight;

	// Reused every frame.
	CullResult terrainCull;
	CullResult buildingCull;
	uint32_t   lastTerrainDrawn     = ~0u;
	uint32_t   lastVisibleBuildings = ~0u;
	std::chrono::steady_clock::time_point lastStatsPrint{};
};
