// p1_010 (GitHub #14): see GpuCulling.hpp.
#include "GpuCulling.hpp"

#include "assets/AssetPaths.hpp"
#include "graphics/gpu/Shader.hpp"
#include "graphics/vulkan/Barriers.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <utility>

namespace
{
	constexpr uint32_t groupSize    = 64;  // numthreads in cull.slang
	constexpr uint32_t bindingCount = 5;

	// The structs below mirror cull.slang.
	struct CullParams
	{
		std::array<glm::vec4, 6> planes;
		glm::vec3                cameraPosition;
		uint32_t                 itemCount;
		uint32_t                 useLod;
	};

	struct TerrainItem
	{
		glm::vec4 boundsMin;
		glm::vec4 boundsMax;
		std::array<TerrainLodRange, terrainLodLevels> levels;
	};

	struct BuildingItem
	{
		glm::vec4  boundsMin;
		glm::vec4  boundsMax;
		uint32_t   firstVertex;
		uint32_t   vertexCount;
		glm::uvec2 padding;
	};

	static_assert(sizeof(CullParams) == 116);  // Vulkan guarantees 128 bytes of push constants.
	static_assert(sizeof(TerrainItem) == 64);
	static_assert(sizeof(BuildingItem) == 48);
	static_assert(sizeof(vk::DrawIndexedIndirectCommand) == 20);
	static_assert(sizeof(vk::DrawIndirectCommand) == 16);

	constexpr vk::PushConstantRange paramsRange
	{
		.stageFlags = vk::ShaderStageFlagBits::eCompute,
		.offset     = 0,
		.size       = sizeof(CullParams)
	};

	// Zero-sized buffers are invalid in Vulkan, so an empty list becomes one unused item.
	template <typename Item>
	Buffer uploadItems(VulkanContext const& context, std::vector<Item> items)
	{
		if (items.empty())
		{
			items.emplace_back();
		}
		return Buffer::forDeviceLocal(context, std::as_bytes(std::span(items)), vk::BufferUsageFlagBits::eStorageBuffer);
	}

	Buffer uploadTerrainItems(VulkanContext const& context, std::span<TerrainChunk const> chunks, TerrainLod const& lod)
	{
		assert(lod.chunkLevels.size() == chunks.size());

		std::vector<TerrainItem> items;
		items.reserve(chunks.size());
		for (size_t c = 0; c < chunks.size(); c++)
		{
			items.push_back(
			{
				.boundsMin = glm::vec4(chunks[c].boundsMin, 0.0f),
				.boundsMax = glm::vec4(chunks[c].boundsMax, 0.0f),
				.levels    = lod.chunkLevels[c]
			});
		}
		return uploadItems(context, std::move(items));
	}

	Buffer uploadBuildingItems(VulkanContext const& context, std::span<BuildingDraw const> buildings)
	{
		std::vector<BuildingItem> items;
		items.reserve(buildings.size());
		for (BuildingDraw const& building : buildings)
		{
			items.push_back(
			{
				.boundsMin   = glm::vec4(building.boundsMin, 0.0f),
				.boundsMax   = glm::vec4(building.boundsMax, 0.0f),
				.firstVertex = building.firstVertex,
				.vertexCount = building.vertexCount,
				.padding     = {}
			});
		}
		return uploadItems(context, std::move(items));
	}

	// Room for every item being visible.
	template <typename Command>
	Buffer createCommandBuffer(VulkanContext const& context, size_t itemCount)
	{
		return Buffer::forStorage(context, std::max<size_t>(itemCount, 1) * sizeof(Command), vk::BufferUsageFlagBits::eIndirectBuffer);
	}

	std::vector<ReadbackBuffer> createReadbackBuffers(VulkanContext const& context, uint32_t framesInFlight)
	{
		std::vector<ReadbackBuffer> buffers;
		buffers.reserve(framesInFlight);
		for (uint32_t i = 0; i < framesInFlight; i++)
		{
			buffers.emplace_back(context, sizeof(GpuCullCounts));
		}
		return buffers;
	}

	vk::raii::DescriptorSetLayout createSetLayout(VulkanContext const& context)
	{
		std::array<vk::DescriptorSetLayoutBinding, bindingCount> bindings;
		for (uint32_t i = 0; i < bindingCount; i++)
		{
			bindings[i] = vk::DescriptorSetLayoutBinding
			{
				.binding         = i,
				.descriptorType  = vk::DescriptorType::eStorageBuffer,
				.descriptorCount = 1,
				.stageFlags      = vk::ShaderStageFlagBits::eCompute
			};
		}

		return vk::raii::DescriptorSetLayout(context.getDevice(), vk::DescriptorSetLayoutCreateInfo
		{
			.bindingCount = bindingCount,
			.pBindings    = bindings.data()
		});
	}

	Pipeline createPipeline(VulkanContext const& context, vk::DescriptorSetLayout setLayout, char const* entryPoint)
	{
		Shader shader(context, AssetPaths::getShader("mesh/cull"), { { vk::ShaderStageFlagBits::eCompute, entryPoint } });

		return Pipeline::compute(context, shader,
		{
			.descriptorSetLayouts = std::span(&setLayout, 1),
			.pushConstants        = std::span(&paramsRange, 1)
		});
	}

	vk::raii::DescriptorPool createDescriptorPool(VulkanContext const& context)
	{
		vk::DescriptorPoolSize const poolSize
		{
			.type            = vk::DescriptorType::eStorageBuffer,
			.descriptorCount = bindingCount
		};

		return vk::raii::DescriptorPool(context.getDevice(), vk::DescriptorPoolCreateInfo
		{
			.flags         = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
			.maxSets       = 1,
			.poolSizeCount = 1,
			.pPoolSizes    = &poolSize
		});
	}

	// buffers[i] goes to binding i.
	vk::raii::DescriptorSet createDescriptorSet(VulkanContext const& context, vk::raii::DescriptorPool const& pool,
	                                            vk::raii::DescriptorSetLayout const& layout,
	                                            std::array<vk::Buffer, bindingCount> const& buffers)
	{
		vk::DescriptorSetAllocateInfo const allocInfo
		{
			.descriptorPool     = pool,
			.descriptorSetCount = 1,
			.pSetLayouts        = &*layout
		};
		vk::raii::DescriptorSet set = std::move(context.getDevice().allocateDescriptorSets(allocInfo).front());

		std::array<vk::DescriptorBufferInfo, bindingCount> infos;
		std::array<vk::WriteDescriptorSet, bindingCount>   writes;
		for (uint32_t i = 0; i < bindingCount; i++)
		{
			infos[i]  = vk::DescriptorBufferInfo{ .buffer = buffers[i], .offset = 0, .range = vk::WholeSize };
			writes[i] = vk::WriteDescriptorSet
			{
				.dstSet          = set,
				.dstBinding      = i,
				.descriptorCount = 1,
				.descriptorType  = vk::DescriptorType::eStorageBuffer,
				.pBufferInfo     = &infos[i]
			};
		}
		context.getDevice().updateDescriptorSets(writes, {});

		return set;
	}
}

GpuCulling::GpuCulling(VulkanContext const& context, uint32_t framesInFlight, std::span<TerrainChunk const> chunks,
                       TerrainLod const& lod, std::span<BuildingDraw const> buildings)
	: chunkCount(static_cast<uint32_t>(chunks.size()))
	, buildingCount(static_cast<uint32_t>(buildings.size()))
	, terrainItems(uploadTerrainItems(context, chunks, lod))
	, terrainCommands(createCommandBuffer<vk::DrawIndexedIndirectCommand>(context, chunks.size()))
	, buildingItems(uploadBuildingItems(context, buildings))
	, buildingCommands(createCommandBuffer<vk::DrawIndirectCommand>(context, buildings.size()))
	, counts(Buffer::forStorage(context, sizeof(GpuCullCounts), vk::BufferUsageFlagBits::eIndirectBuffer))
	, countsReadback(createReadbackBuffers(context, framesInFlight))
	, countsWritten(framesInFlight, false)
	, setLayout(createSetLayout(context))
	, terrainPipeline(createPipeline(context, *setLayout, "terrainMain"))
	, buildingPipeline(createPipeline(context, *setLayout, "buildingMain"))
	, descriptorPool(createDescriptorPool(context))
	, descriptorSet(createDescriptorSet(context, descriptorPool, setLayout,
		{
			*terrainItems.getHandle(), *terrainCommands.getHandle(),
			*buildingItems.getHandle(), *buildingCommands.getHandle(),
			*counts.getHandle()
		}))
{
}

void GpuCulling::recordCull(vk::raii::CommandBuffer const& commandBuffer, uint32_t frameIndex, Frustum const& frustum,
                            glm::vec3 cameraPosition, bool useLod)
{
	// The previous frame may still read the counts, as draw counts or for its readback copy.
	memoryBarrier(commandBuffer,
	{
		.srcStage  = vk::PipelineStageFlagBits2::eDrawIndirect | vk::PipelineStageFlagBits2::eTransfer | vk::PipelineStageFlagBits2::eComputeShader,
		.srcAccess = vk::AccessFlagBits2::eShaderStorageWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eTransfer,
		.dstAccess = vk::AccessFlagBits2::eTransferWrite
	});
	commandBuffer.fillBuffer(*counts.getHandle(), 0, vk::WholeSize, 0);
	memoryBarrier(commandBuffer,
	{
		.srcStage  = vk::PipelineStageFlagBits2::eTransfer,
		.srcAccess = vk::AccessFlagBits2::eTransferWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eComputeShader,
		.dstAccess = vk::AccessFlagBits2::eShaderStorageRead | vk::AccessFlagBits2::eShaderStorageWrite
	});

	CullParams params
	{
		.planes         = frustum.planes,
		.cameraPosition = cameraPosition,
		.itemCount      = 0,
		.useLod         = useLod ? 1u : 0u
	};
	std::array const sets{ *descriptorSet };

	// No barrier between the two: they write different commands and different counters.
	auto const dispatch = [&](Pipeline const& pipeline, uint32_t itemCount)
	{
		if (itemCount == 0)
		{
			return;
		}

		params.itemCount = itemCount;
		pipeline.bind(commandBuffer);
		pipeline.bindDescriptorSets(commandBuffer, sets);
		commandBuffer.pushConstants<CullParams>(*pipeline.getLayout(), vk::ShaderStageFlagBits::eCompute, 0, params);
		commandBuffer.dispatch((itemCount + groupSize - 1) / groupSize, 1, 1);
	};
	dispatch(terrainPipeline, chunkCount);
	dispatch(buildingPipeline, buildingCount);

	// Copy the counts for readCounts().
	memoryBarrier(commandBuffer,
	{
		.srcStage  = vk::PipelineStageFlagBits2::eComputeShader,
		.srcAccess = vk::AccessFlagBits2::eShaderStorageWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eTransfer,
		.dstAccess = vk::AccessFlagBits2::eTransferRead
	});
	commandBuffer.copyBuffer(*counts.getHandle(), countsReadback[frameIndex].getHandle(), vk::BufferCopy(0, 0, sizeof(GpuCullCounts)));
	memoryBarrier(commandBuffer,
	{
		.srcStage  = vk::PipelineStageFlagBits2::eTransfer,
		.srcAccess = vk::AccessFlagBits2::eTransferWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eHost,
		.dstAccess = vk::AccessFlagBits2::eHostRead
	});
	countsWritten[frameIndex] = true;
}

void GpuCulling::drawTerrain(vk::raii::CommandBuffer const& commandBuffer) const
{
	commandBuffer.drawIndexedIndirectCount(*terrainCommands.getHandle(), 0,
	                                       *counts.getHandle(), offsetof(GpuCullCounts, terrainDraws),
	                                       chunkCount, sizeof(vk::DrawIndexedIndirectCommand));
}

void GpuCulling::drawBuildings(vk::raii::CommandBuffer const& commandBuffer) const
{
	commandBuffer.drawIndirectCount(*buildingCommands.getHandle(), 0,
	                                *counts.getHandle(), offsetof(GpuCullCounts, buildingDraws),
	                                buildingCount, sizeof(vk::DrawIndirectCommand));
}

std::optional<GpuCullCounts> GpuCulling::readCounts(uint32_t frameIndex) const
{
	if (!countsWritten[frameIndex])
	{
		return std::nullopt;
	}

	GpuCullCounts result;
	std::memcpy(&result, countsReadback[frameIndex].getMapped(), sizeof(result));
	return result;
}
