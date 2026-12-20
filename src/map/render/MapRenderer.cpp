#include "MapRenderer.hpp"

#include "assets/AssetPaths.hpp"
#include "assets/ImageLoader.hpp"
#include "graphics/gpu/Shader.hpp"
#include "map/render/MapVertexLayout.hpp"

#include <array>
#include <span>
#include <utility>

#include <imgui.h>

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
		Shader shader(context, AssetPaths::getShader("map/terrain"),
		{
			{ vk::ShaderStageFlagBits::eVertex,   "vertMain" },
			{ vk::ShaderStageFlagBits::eFragment, "fragMain" }
		});

		std::array const setLayouts{ setup.frameSetLayout, albedoSetLayout };

		return Pipeline::graphics(context, shader,
		{
			.targets              = setup.formats,
			.descriptorSetLayouts = setLayouts,
			.vertexInput          = terrainVertexInput,
			.depth                = DepthMode::TestAndWrite,
			.blend                = BlendMode::Opaque,
			.cull                 = CullMode::Back
		});
	}

	Pipeline createBuildingPipeline(VulkanContext const& context, FeatureSetup const& setup)
	{
		Shader shader(context, AssetPaths::getShader("map/building"),
		{
			{ vk::ShaderStageFlagBits::eVertex,   "vertMain" },
			{ vk::ShaderStageFlagBits::eGeometry, "geomMain" },
			{ vk::ShaderStageFlagBits::eFragment, "fragMain" }
		});

		std::array const setLayouts{ setup.frameSetLayout };

		return Pipeline::graphics(context, shader,
		{
			.targets              = setup.formats,
			.descriptorSetLayouts = setLayouts,
			.vertexInput          = buildingVertexInput,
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

	// The albedo covers exactly the map, so it is clamped, not repeated.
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
}

MapRenderer::MapRenderer(VulkanContext const& context, FeatureSetup const& setup, MapScene const& scene, MapRendererConfig const& mapConfig)
	: config(mapConfig)
	, albedoSetLayout(createAlbedoSetLayout(context))
	, terrainPipeline(createTerrainPipeline(context, setup, *albedoSetLayout))
	, buildingPipeline(createBuildingPipeline(context, setup))
	, terrainLod(buildTerrainLod(scene.terrain))
	, terrainVertices(Buffer::forDeviceLocal(context, bytesOf(terrainLod.vertices), vk::BufferUsageFlagBits::eVertexBuffer))
	, terrainIndices(Buffer::forDeviceLocal(context, bytesOf(terrainLod.indices), vk::BufferUsageFlagBits::eIndexBuffer))
	, terrainChunks(scene.terrain.chunks)
	, buildingDraws(scene.buildings.buildings)
	, albedo(context, loadImage(scene.data.albedoPath))
	, albedoSampler(createAlbedoSampler(context))
	, descriptorPool(createDescriptorPool(context))
	, albedoSet(createAlbedoSet(context, descriptorPool, albedoSetLayout, albedo, albedoSampler))
{
	// Uploaded; only terrainLod.chunkLevels is needed from here on.
	terrainLod.vertices = {};
	terrainLod.indices  = {};

	// Zero-sized buffers are invalid in Vulkan.
	if (!scene.buildings.vertices.empty())
	{
		buildingVertices = Buffer::forDeviceLocal(context, bytesOf(scene.buildings.vertices), vk::BufferUsageFlagBits::eVertexBuffer);
	}
}

void MapRenderer::recordOpaque(FeatureFrame const& frame)
{
	vk::raii::CommandBuffer const& commandBuffer = frame.commandBuffer;
	Frustum const frustum = Frustum::fromViewProjection(frame.uniforms.viewProj);

	// Terrain: one draw per run of visible chunks of the same level. With LOD off, every chunk at level 0.
	cullTerrainLod(frustum, glm::vec3(frame.uniforms.cameraPos), terrainChunks, terrainLod, config.terrainLod, terrainCull);

	terrainPipeline.bind(commandBuffer);
	std::array const terrainSets{ frame.frameSet, *albedoSet };
	terrainPipeline.bindDescriptorSets(commandBuffer, terrainSets);
	commandBuffer.bindVertexBuffers(0, *terrainVertices.getHandle(), { 0 });
	commandBuffer.bindIndexBuffer(*terrainIndices.getHandle(), 0, vk::IndexType::eUint32);

	for (DrawRange const& range : terrainCull.ranges)
	{
		commandBuffer.drawIndexed(range.count, 1, range.first, 0, 0);
	}

	// Buildings: the geometry shader extrudes each footprint triangle.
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
}

void MapRenderer::buildUi()
{
	ImGui::Checkbox("Terrain LOD", &config.terrainLod);

	// From the last recorded frame: the UI is built before this frame's recordOpaque().
	static_assert(terrainLodLevels == 4, "update the per-level line below");
	ImGui::Text("Terrain chunks: %u / %u visible", terrainCull.visible, terrainCull.total);
	ImGui::Text("  per LOD level: %u %u %u %u", terrainCull.perLevel[0], terrainCull.perLevel[1],
	            terrainCull.perLevel[2], terrainCull.perLevel[3]);
	ImGui::Text("Buildings: %u / %u visible", buildingCull.visible, buildingCull.total);
}
