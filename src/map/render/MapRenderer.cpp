// p1_005 (GitHub #9): see MapRenderer.hpp.
#include "MapRenderer.hpp"

#include "assets/AssetPaths.hpp"
#include "assets/ImageLoader.hpp"
#include "graphics/gpu/Shader.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string_view>
#include <utility>

namespace
{
	constexpr vk::DescriptorSetLayoutBinding albedoBinding
	{
		.binding         = 0,
		.descriptorType  = vk::DescriptorType::eCombinedImageSampler,
		.descriptorCount = 1,
		.stageFlags      = vk::ShaderStageFlagBits::eFragment
	};

	vk::raii::DescriptorSetLayout createAlbedoSetLayout(VulkanContext const& context)
	{
		return vk::raii::DescriptorSetLayout(context.getDevice(), vk::DescriptorSetLayoutCreateInfo
		{
			.bindingCount = 1,
			.pBindings    = &albedoBinding
		});
	}

	Pipeline createTerrainPipeline(VulkanContext const& context, FeatureSetup const& setup, vk::DescriptorSetLayout albedoSetLayout)
	{
		Shader shader(context, AssetPaths::getShader("mesh/terrain"),
		{
			{ vk::ShaderStageFlagBits::eVertex,   "vertMain" },
			{ vk::ShaderStageFlagBits::eFragment, "fragMain" }
		});

		auto const binding    = TerrainVertex::getBindingDescription();
		auto const attributes = TerrainVertex::getAttributeDescriptions();
		std::array const setLayouts{ setup.frameSetLayout, albedoSetLayout };

		return Pipeline::graphics(context, shader,
		{
			.targets              = setup.formats,
			.descriptorSetLayouts = setLayouts,
			.vertexInput          = { .bindings = std::span(&binding, 1), .attributes = attributes },
			.depth                = DepthMode::TestAndWrite,
			.blend                = BlendMode::Opaque,
			.cull                 = CullMode::Back
		});
	}

	Pipeline createBuildingPipeline(VulkanContext const& context, FeatureSetup const& setup)
	{
		Shader shader(context, AssetPaths::getShader("mesh/building"),
		{
			{ vk::ShaderStageFlagBits::eVertex,   "vertMain" },
			{ vk::ShaderStageFlagBits::eGeometry, "geomMain" },
			{ vk::ShaderStageFlagBits::eFragment, "fragMain" }
		});

		auto const binding    = BuildingVertex::getBindingDescription();
		auto const attributes = BuildingVertex::getAttributeDescriptions();
		std::array const setLayouts{ setup.frameSetLayout };

		return Pipeline::graphics(context, shader,
		{
			.targets              = setup.formats,
			.descriptorSetLayouts = setLayouts,
			.vertexInput          = { .bindings = std::span(&binding, 1), .attributes = attributes },
			.depth                = DepthMode::TestAndWrite,
			.blend                = BlendMode::Opaque,
			.cull                 = CullMode::Back
		});
	}

	template <typename T>
	std::span<std::byte const> bytesOf(std::vector<T> const& values)
	{
		return std::as_bytes(std::span(values));
	}

	// p1_001: the albedo covers exactly the map, so it is clamped, not repeated.
	vk::raii::Sampler createAlbedoSampler(VulkanContext const& context)
	{
		vk::PhysicalDeviceProperties const properties = context.getPhysicalDevice().getProperties();

		return vk::raii::Sampler(context.getDevice(), vk::SamplerCreateInfo
		{
			.magFilter        = vk::Filter::eLinear,
			.minFilter        = vk::Filter::eLinear,
			.mipmapMode       = vk::SamplerMipmapMode::eLinear,
			.addressModeU     = vk::SamplerAddressMode::eClampToEdge,
			.addressModeV     = vk::SamplerAddressMode::eClampToEdge,
			.addressModeW     = vk::SamplerAddressMode::eClampToEdge,
			.anisotropyEnable = vk::True,
			.maxAnisotropy    = properties.limits.maxSamplerAnisotropy,
			.compareEnable    = vk::False,
			.compareOp        = vk::CompareOp::eAlways
		});
	}

	vk::raii::DescriptorPool createDescriptorPool(VulkanContext const& context)
	{
		vk::DescriptorPoolSize const poolSize
		{
			.type            = albedoBinding.descriptorType,
			.descriptorCount = 1
		};

		return vk::raii::DescriptorPool(context.getDevice(), vk::DescriptorPoolCreateInfo
		{
			.flags         = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
			.maxSets       = 1,
			.poolSizeCount = 1,
			.pPoolSizes    = &poolSize
		});
	}

	vk::raii::DescriptorSet createAlbedoSet(VulkanContext const& context, vk::raii::DescriptorPool const& pool,
	                                        vk::raii::DescriptorSetLayout const& layout, Texture const& texture,
	                                        vk::raii::Sampler const& sampler)
	{
		vk::DescriptorSetAllocateInfo const allocInfo
		{
			.descriptorPool     = pool,
			.descriptorSetCount = 1,
			.pSetLayouts        = &*layout
		};
		vk::raii::DescriptorSet set = std::move(context.getDevice().allocateDescriptorSets(allocInfo).front());

		vk::DescriptorImageInfo const imageInfo
		{
			.sampler     = sampler,
			.imageView   = texture.getImage().getView(),
			.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal
		};

		context.getDevice().updateDescriptorSets(vk::WriteDescriptorSet
		{
			.dstSet          = set,
			.dstBinding      = albedoBinding.binding,
			.descriptorCount = 1,
			.descriptorType  = albedoBinding.descriptorType,
			.pImageInfo      = &imageInfo
		}, {});

		return set;
	}

	float highestPoint(MapScene const& scene)
	{
		float height = 0.0f;
		for (TerrainChunk const& chunk : scene.terrain.chunks)
		{
			height = std::max(height, chunk.boundsMax.z);
		}
		for (BuildingDraw const& building : scene.buildings.buildings)
		{
			height = std::max(height, building.boundsMax.z);
		}
		return height;
	}
}

std::filesystem::path MapRenderer::defaultMapDirectory()
{
	char const* name = std::getenv("VR_MAP");
	return std::filesystem::path(VR_ASSET_DIR) / "maps" / (name != nullptr && *name != '\0' ? name : "sample");
}

MapRenderer::MapRenderer(VulkanContext const& context, FeatureSetup const& setup, std::filesystem::path const& mapDirectory)
	: MapRenderer(context, setup, loadMapScene(mapDirectory))
{
}

MapRenderer::MapRenderer(VulkanContext const& context, FeatureSetup const& setup, MapScene const& scene)
	: albedoSetLayout(createAlbedoSetLayout(context))
	, terrainPipeline(createTerrainPipeline(context, setup, *albedoSetLayout))
	, buildingPipeline(createBuildingPipeline(context, setup))
	, terrainLod(buildTerrainLod(scene.terrain))
	, terrainVertices(Buffer::forDeviceLocal(context, bytesOf(terrainLod.vertices), vk::BufferUsageFlagBits::eVertexBuffer))
	, terrainIndices(Buffer::forDeviceLocal(context, bytesOf(terrainLod.indices), vk::BufferUsageFlagBits::eIndexBuffer))
	, terrainChunks(scene.terrain.chunks)
	, terrainChunksFull(scene.terrain.chunks)
	, buildingDraws(scene.buildings.buildings)
	, albedo(context, loadImage(scene.data.albedoPath))
	, albedoSampler(createAlbedoSampler(context))
	, descriptorPool(createDescriptorPool(context))
	, albedoSet(createAlbedoSet(context, descriptorPool, albedoSetLayout, albedo, albedoSampler))
	, mapSize(scene.data.size)
	, maxHeight(highestPoint(scene))
{
	// p1_014: the buffers hold the LOD index lists, so "LOD off" draws level 0 of every chunk.
	for (size_t c = 0; c < terrainChunksFull.size(); c++)
	{
		terrainChunksFull[c].firstIndex = terrainLod.chunkLevels[c][0].firstIndex;
		terrainChunksFull[c].indexCount = terrainLod.chunkLevels[c][0].indexCount;
	}
	terrainLod.vertices = {};
	terrainLod.indices  = {};

	char const* lodSetting = std::getenv("VR_LOD");
	useLod = lodSetting == nullptr || std::string_view(lodSetting) != "0";

	// Zero-sized buffers are invalid in Vulkan.
	if (!scene.buildings.vertices.empty())
	{
		buildingVertices = Buffer::forDeviceLocal(context, bytesOf(scene.buildings.vertices), vk::BufferUsageFlagBits::eVertexBuffer);
	}

	std::printf("map: %s, %.0f x %.0f m, %zu terrain chunks, %zu buildings, terrain LOD %s\n",
	            scene.data.name.c_str(), mapSize.x, mapSize.y, terrainChunks.size(), buildingDraws.size(), useLod ? "on" : "off");
}

void MapRenderer::placeCamera(Camera& camera) const
{
	float const extent = std::max(mapSize.x, mapSize.y);
	glm::vec3 const center{ 0.0f, 0.0f, maxHeight * 0.25f };
	glm::vec3 const start { -0.45f * mapSize.x, -0.45f * mapSize.y, maxHeight + 0.35f * extent };

	camera.lookAt(start, center);
	camera.setMoveSpeed(extent / 10.0f);
	camera.setClipRange(0.5f, 4.0f * extent);
}

void MapRenderer::recordOpaque(FeatureFrame const& frame)
{
	vk::raii::CommandBuffer const& commandBuffer = frame.commandBuffer;
	Frustum const frustum = Frustum::fromViewProjection(frame.uniforms.viewProj);

	// p1_007, p1_014: terrain, one draw per run of visible chunks of the same level.
	if (useLod)
	{
		cullTerrainLod(frustum, glm::vec3(frame.uniforms.cameraPos), terrainChunks, terrainLod, terrainCull);
	}
	else
	{
		cullTerrainChunks(frustum, terrainChunksFull, terrainCull);
	}

	terrainPipeline.bind(commandBuffer);
	std::array const terrainSets{ frame.frameSet, *albedoSet };
	terrainPipeline.bindDescriptorSets(commandBuffer, terrainSets);
	commandBuffer.bindVertexBuffers(0, *terrainVertices.getHandle(), { 0 });
	commandBuffer.bindIndexBuffer(*terrainIndices.getHandle(), 0, vk::IndexType::eUint32);

	for (DrawRange const& range : terrainCull.ranges)
	{
		commandBuffer.drawIndexed(range.count, 1, range.first, 0, 0);
	}

	// p1_008: buildings, the geometry shader extrudes each footprint triangle.
	if (buildingVertices)
	{
		cullBuildings(frustum, buildingDraws, buildingCull);

		buildingPipeline.bind(commandBuffer);
		std::array const buildingSets{ frame.frameSet };
		buildingPipeline.bindDescriptorSets(commandBuffer, buildingSets);
		commandBuffer.bindVertexBuffers(0, *buildingVertices->getHandle(), { 0 });

		for (DrawRange const& range : buildingCull.ranges)
		{
			commandBuffer.draw(range.count, 1, range.first, 0);
		}
	}

	printCullStats();
}

// p1_009: culling stats, printed when they change, at most once per second.
void MapRenderer::printCullStats()
{
	auto const now = std::chrono::steady_clock::now();
	bool const changed = terrainCull.drawn != lastTerrainDrawn || buildingCull.visible != lastVisibleBuildings;
	if (!changed || now - lastStatsPrint < std::chrono::seconds(1))
	{
		return;
	}

	lastStatsPrint       = now;
	lastTerrainDrawn     = terrainCull.drawn;
	lastVisibleBuildings = buildingCull.visible;

	std::printf("culling: terrain chunks %u/%u (%zu draws, %u triangles, per LOD level %u/%u/%u/%u), buildings %u/%u (%zu draws)\n",
	            terrainCull.visible, terrainCull.total, terrainCull.ranges.size(), terrainCull.drawn / 3,
	            terrainCull.perLevel[0], terrainCull.perLevel[1], terrainCull.perLevel[2], terrainCull.perLevel[3],
	            buildingCull.visible, buildingCull.total, buildingCull.ranges.size());
}
