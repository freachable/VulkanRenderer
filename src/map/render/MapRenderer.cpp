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
	using Clock = std::chrono::steady_clock;

	// p1_010: spans of the GPU timer.
	enum TimerSpan : uint32_t { CullSpan, DrawSpan, SpanCount };

	double millisecondsSince(Clock::time_point start)
	{
		return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
	}

	bool environmentIs(char const* name, std::string_view value)
	{
		char const* setting = std::getenv(name);
		return setting != nullptr && value == setting;
	}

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
	, gpuCulling(context, setup.framesInFlight, terrainChunks, terrainLod, buildingDraws)
	, gpuTimer(context, setup.framesInFlight, SpanCount)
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

	useLod        = !environmentIs("VR_LOD", "0");
	useGpuCulling = !environmentIs("VR_CULL", "cpu");
	showTimings   = environmentIs("VR_TIMING", "1");

	// Zero-sized buffers are invalid in Vulkan.
	if (!scene.buildings.vertices.empty())
	{
		buildingVertices = Buffer::forDeviceLocal(context, bytesOf(scene.buildings.vertices), vk::BufferUsageFlagBits::eVertexBuffer);
	}

	std::printf("map: %s, %.0f x %.0f m, %zu terrain chunks, %zu buildings, terrain LOD %s, culling on the %s\n",
	            scene.data.name.c_str(), mapSize.x, mapSize.y, terrainChunks.size(), buildingDraws.size(), useLod ? "on" : "off",
	            useGpuCulling ? "GPU" : "CPU");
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

void MapRenderer::recordCompute(FeatureFrame const& frame)
{
	// The frame's fence was waited for, so the GPU results of its last use are ready.
	gpuTimer.newFrame(frame.commandBuffer, frame.frameIndex);
	timings.gpuCull += gpuTimer.getMilliseconds(CullSpan);
	timings.gpuDraw += gpuTimer.getMilliseconds(DrawSpan);

	if (!useGpuCulling)
	{
		return;
	}

	if (std::optional<GpuCullCounts> const counts = gpuCulling.readCounts(frame.frameIndex))
	{
		printCullStats(
		{
			.chunks        = counts->terrainDraws,
			.chunkDraws    = counts->terrainDraws,
			.triangles     = counts->terrainIndices / 3,
			.buildings     = counts->buildingDraws,
			.buildingDraws = counts->buildingDraws,
			.perLevel      = counts->perLevel
		});
	}

	Clock::time_point const start = Clock::now();
	gpuTimer.begin(frame.commandBuffer, CullSpan);
	gpuCulling.recordCull(frame.commandBuffer, frame.frameIndex, Frustum::fromViewProjection(frame.uniforms.viewProj),
	                      glm::vec3(frame.uniforms.cameraPos), useLod);
	gpuTimer.end(frame.commandBuffer, CullSpan);
	timings.cpu += millisecondsSince(start);
}

void MapRenderer::recordOpaque(FeatureFrame const& frame)
{
	vk::raii::CommandBuffer const& commandBuffer = frame.commandBuffer;
	Clock::time_point const start = Clock::now();

	if (!useGpuCulling)
	{
		cullOnCpu(frame);
	}

	gpuTimer.begin(commandBuffer, DrawSpan);

	// p1_007, p1_014: terrain.
	terrainPipeline.bind(commandBuffer);
	std::array const terrainSets{ frame.frameSet, *albedoSet };
	terrainPipeline.bindDescriptorSets(commandBuffer, terrainSets);
	commandBuffer.bindVertexBuffers(0, *terrainVertices.getHandle(), { 0 });
	commandBuffer.bindIndexBuffer(*terrainIndices.getHandle(), 0, vk::IndexType::eUint32);
	drawTerrain(commandBuffer);

	// p1_008: buildings, the geometry shader extrudes each footprint triangle.
	if (buildingVertices)
	{
		buildingPipeline.bind(commandBuffer);
		std::array const buildingSets{ frame.frameSet };
		buildingPipeline.bindDescriptorSets(commandBuffer, buildingSets);
		commandBuffer.bindVertexBuffers(0, *buildingVertices->getHandle(), { 0 });
		drawBuildings(commandBuffer);
	}

	gpuTimer.end(commandBuffer, DrawSpan);
	timings.cpu += millisecondsSince(start);
	timings.frames++;

	if (!useGpuCulling)
	{
		printCullStats(
		{
			.chunks        = terrainCull.visible,
			.chunkDraws    = static_cast<uint32_t>(terrainCull.ranges.size()),
			.triangles     = terrainCull.drawn / 3,
			.buildings     = buildingCull.visible,
			.buildingDraws = static_cast<uint32_t>(buildingCull.ranges.size()),
			.perLevel      = terrainCull.perLevel
		});
	}
	if (showTimings)
	{
		printTimings();
	}
}

// p1_009, p1_014
void MapRenderer::cullOnCpu(FeatureFrame const& frame)
{
	Frustum const frustum = Frustum::fromViewProjection(frame.uniforms.viewProj);

	if (useLod)
	{
		cullTerrainLod(frustum, glm::vec3(frame.uniforms.cameraPos), terrainChunks, terrainLod, terrainCull);
	}
	else
	{
		cullTerrainChunks(frustum, terrainChunksFull, terrainCull);
	}
	cullBuildings(frustum, buildingDraws, buildingCull);
}

void MapRenderer::drawTerrain(vk::raii::CommandBuffer const& commandBuffer) const
{
	if (useGpuCulling)
	{
		gpuCulling.drawTerrain(commandBuffer);
		return;
	}
	for (DrawRange const& range : terrainCull.ranges)
	{
		commandBuffer.drawIndexed(range.count, 1, range.first, 0, 0);
	}
}

void MapRenderer::drawBuildings(vk::raii::CommandBuffer const& commandBuffer) const
{
	if (useGpuCulling)
	{
		gpuCulling.drawBuildings(commandBuffer);
		return;
	}
	for (DrawRange const& range : buildingCull.ranges)
	{
		commandBuffer.draw(range.count, 1, range.first, 0);
	}
}

// p1_009: culling stats, printed when they change, at most once per second.
void MapRenderer::printCullStats(CullStats const& stats)
{
	auto const now = Clock::now();
	if (stats == printedStats || now - lastStatsPrint < std::chrono::seconds(1))
	{
		return;
	}

	lastStatsPrint = now;
	printedStats   = stats;

	std::printf("culling: terrain chunks %u/%zu (%u draws, %u triangles, per LOD level %u/%u/%u/%u), buildings %u/%zu (%u draws)\n",
	            stats.chunks, terrainChunks.size(), stats.chunkDraws, stats.triangles,
	            stats.perLevel[0], stats.perLevel[1], stats.perLevel[2], stats.perLevel[3],
	            stats.buildings, buildingDraws.size(), stats.buildingDraws);
}

// p1_010: averages over the last second.
void MapRenderer::printTimings()
{
	auto const now = Clock::now();
	if (now - lastTimingsPrint < std::chrono::seconds(1))
	{
		return;
	}

	double const frames = timings.frames;
	std::printf("timing: %s culling, CPU %.4f ms (cull + record), GPU cull %.4f ms, GPU draw %.4f ms, %u frames\n",
	            useGpuCulling ? "GPU" : "CPU", timings.cpu / frames, timings.gpuCull / frames, timings.gpuDraw / frames, timings.frames);

	lastTimingsPrint = now;
	timings          = {};
}
