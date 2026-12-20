#pragma once

#include "graphics/gpu/Buffer.hpp"
#include "graphics/gpu/Pipeline.hpp"
#include "graphics/gpu/Texture.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "map/MapScene.hpp"
#include "map/culling/MapCulling.hpp"
#include "map/mesh/TerrainLod.hpp"

#include <optional>
#include <vector>

struct MapRendererConfig
{
	bool terrainLod = true;  // Off: every terrain chunk is drawn at full detail. Can be toggled in the UI.
};

// Draws the map in the renderer's opaque phase: the terrain with the albedo texture and sun lighting,
// and the buildings extruded by a geometry shader. Terrain chunks and buildings are frustum culled on
// the CPU each frame, and each terrain chunk is drawn at a level of detail chosen by its distance to
// the camera.
class MapRenderer
{
public:
	// Uploads terrain, buildings and the albedo texture; the scene is not kept. Throws if the albedo cannot be loaded.
	MapRenderer(VulkanContext const& context, FeatureSetup const& setup, MapScene const& scene, MapRendererConfig const& mapConfig);

	MapRenderer(MapRenderer const&) = delete;
	MapRenderer& operator=(MapRenderer const&) = delete;
	MapRenderer(MapRenderer&&) = delete;
	MapRenderer& operator=(MapRenderer&&) = delete;

	void recordOpaque(FeatureFrame const& frame);

	// Debug widgets in the current ImGui window: the LOD toggle and the last frame's cull counts.
	void buildUi();

private:
	MapRendererConfig config;

	// Declared before the pipelines: the terrain pipeline layout is created from it.
	vk::raii::DescriptorSetLayout albedoSetLayout; // set 1 of the terrain pipeline

	Pipeline terrainPipeline;
	Pipeline buildingPipeline;

	// Declared before the terrain buffers: they are filled from it. Its vertices and indices are
	// released afterwards; the per-chunk ranges are kept.
	TerrainLod                terrainLod;
	Buffer                    terrainVertices;
	Buffer                    terrainIndices;
	std::vector<TerrainChunk> terrainChunks;  // Bounds for culling and LOD selection.

	std::optional<Buffer>     buildingVertices; // Empty for a map without buildings.
	std::vector<BuildingDraw> buildingDraws;

	Texture           albedo;
	vk::raii::Sampler albedoSampler;

	// Declared before the set, so the set is destroyed before its pool.
	vk::raii::DescriptorPool descriptorPool;
	vk::raii::DescriptorSet  albedoSet;

	// Reused every frame.
	CullResult terrainCull;
	CullResult buildingCull;
};
