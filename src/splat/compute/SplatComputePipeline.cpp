// P2
#include "splat/compute/SplatComputePipeline.hpp"

#include "assets/AssetPaths.hpp"
#include "graphics/gpu/Shader.hpp"
#include "graphics/vulkan/Barriers.hpp"

#define VRDX_IMPLEMENTATION
#include <vk_radix_sort.h>

#include <array>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace
{
	constexpr uint32_t kSet1BindingCount = 5;

	vk::raii::DescriptorSetLayout createSet1Layout(VulkanContext const& context)
	{
		std::array<vk::DescriptorSetLayoutBinding, kSet1BindingCount> bindings{};
		for (uint32_t i = 0; i < kSet1BindingCount; ++i)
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
			.bindingCount = static_cast<uint32_t>(bindings.size()),
			.pBindings    = bindings.data()
		});
	}

	vk::raii::DescriptorPool createDescriptorPool(VulkanContext const& context)
	{
		vk::DescriptorPoolSize poolSize
		{
			.type            = vk::DescriptorType::eStorageBuffer,
			.descriptorCount = kSet1BindingCount
		};

		return vk::raii::DescriptorPool(context.getDevice(), vk::DescriptorPoolCreateInfo
		{
			.flags         = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
			.maxSets       = 1,
			.poolSizeCount = 1,
			.pPoolSizes    = &poolSize
		});
	}

	Pipeline createProjectPipeline(
		VulkanContext const& context,
		vk::DescriptorSetLayout frameSetLayout,
		vk::DescriptorSetLayout set1Layout)
	{
		// Single-entry Slang SPIR-V shaders emit OpEntryPoint named "main".
		Shader shader(context, AssetPaths::getShader("splat/project"), {
			{ vk::ShaderStageFlagBits::eCompute, "main" }
		});

		std::array<vk::DescriptorSetLayout, 2> layouts = { frameSetLayout, set1Layout };
		vk::PushConstantRange pushRange
		{
			.stageFlags = vk::ShaderStageFlagBits::eCompute,
			.offset     = 0,
			.size       = sizeof(SplatComputePushConstants)
		};

		return Pipeline::compute(context, shader, ComputePipelineConfig
		{
			.descriptorSetLayouts = layouts,
			.pushConstants        = { &pushRange, 1 }
		});
	}

	VrdxSorter createRadixSorter(VulkanContext const& context)
	{
		VrdxSorterCreateInfo createInfo
		{
			.physicalDevice = *context.getPhysicalDevice(),
			.device         = *context.getDevice(),
			.pipelineCache  = VK_NULL_HANDLE
		};

		VrdxSorter sorter = VK_NULL_HANDLE;
		VkResult const res = vrdxCreateSorter(&createInfo, &sorter);
		if (res != VK_SUCCESS || sorter == VK_NULL_HANDLE)
		{
			throw std::runtime_error("vrdxCreateSorter failed");
		}
		return sorter;
	}

	Buffer createSortStorageBuffer(VulkanContext const& context, VrdxSorter sorter, uint32_t maxGaussians)
	{
		VrdxSorterStorageRequirements req{};
		vrdxGetSorterStorageRequirements(sorter, maxGaussians, VRDX_SORT_MODE_KEY_VALUE, &req);
		return Buffer::forStorage(context, req.size);
	}
}

SplatComputePipeline::SplatComputePipeline(VulkanContext const& context, vk::DescriptorSetLayout frameSetLayout, uint32_t maxGaussians)
	: maxGaussians(maxGaussians)
	, inputGaussians(Buffer::forStorage(context, sizeof(Gaussian) * maxGaussians))
	, projectedBuffer(Buffer::forStorage(context, sizeof(ProjectedSplat2D) * maxGaussians))
	, indirectBuffer(Buffer::forStorage(context, sizeof(DrawIndirectCommand), vk::BufferUsageFlagBits::eIndirectBuffer))
	, sortKeysBuffer(Buffer::forStorage(context, sizeof(uint32_t) * maxGaussians))
	, sortValuesBuffer(Buffer::forStorage(context, sizeof(uint32_t) * maxGaussians))
	, sortStorageBuffer(Buffer::forStorage(context, 256))
	, set1Layout(createSet1Layout(context))
	, descriptorPool(createDescriptorPool(context))
	, projectPipeline(createProjectPipeline(context, frameSetLayout, *set1Layout))
	, sorter(createRadixSorter(context))
{
	if (maxGaussians == 0)
	{
		throw std::invalid_argument("SplatComputePipeline requires maxGaussians > 0");
	}

	// Reallocate scratch storage to exact vk_radix_sort requirements now that `sorter` is created.
	sortStorageBuffer = createSortStorageBuffer(context, sorter, maxGaussians);

	vk::DescriptorSetAllocateInfo allocInfo
	{
		.descriptorPool     = *descriptorPool,
		.descriptorSetCount = 1,
		.pSetLayouts        = &*set1Layout
	};
	set1Descriptor = std::move(context.getDevice().allocateDescriptorSets(allocInfo).front());

	std::array<vk::DescriptorBufferInfo, kSet1BindingCount> bufferInfos =
	{
		vk::DescriptorBufferInfo{ .buffer = *inputGaussians.getHandle(),   .offset = 0, .range = sizeof(Gaussian) * maxGaussians },
		vk::DescriptorBufferInfo{ .buffer = *projectedBuffer.getHandle(),  .offset = 0, .range = sizeof(ProjectedSplat2D) * maxGaussians },
		vk::DescriptorBufferInfo{ .buffer = *indirectBuffer.getHandle(),   .offset = 0, .range = sizeof(DrawIndirectCommand) },
		vk::DescriptorBufferInfo{ .buffer = *sortKeysBuffer.getHandle(),   .offset = 0, .range = sizeof(uint32_t) * maxGaussians },
		vk::DescriptorBufferInfo{ .buffer = *sortValuesBuffer.getHandle(), .offset = 0, .range = sizeof(uint32_t) * maxGaussians }
	};

	std::array<vk::WriteDescriptorSet, kSet1BindingCount> writes{};
	for (uint32_t i = 0; i < kSet1BindingCount; ++i)
	{
		writes[i] = vk::WriteDescriptorSet
		{
			.dstSet          = *set1Descriptor,
			.dstBinding      = i,
			.descriptorCount = 1,
			.descriptorType  = vk::DescriptorType::eStorageBuffer,
			.pBufferInfo     = &bufferInfos[i]
		};
	}
	context.getDevice().updateDescriptorSets(writes, {});
}

SplatComputePipeline::~SplatComputePipeline()
{
	if (sorter != VK_NULL_HANDLE)
	{
		vrdxDestroySorter(sorter);
		sorter = VK_NULL_HANDLE;
	}
}

void SplatComputePipeline::upload(VulkanContext const& context, std::span<Gaussian const> gaussians)
{
	if (gaussians.size() > maxGaussians)
	{
		throw std::invalid_argument("Gaussian upload count exceeds SplatComputePipeline capacity");
	}

	activeGaussianCount = static_cast<uint32_t>(gaussians.size());
	if (activeGaussianCount == 0)
	{
		return;
	}

	std::span<std::byte const> const rawBytes(
		reinterpret_cast<std::byte const*>(gaussians.data()),
		gaussians.size_bytes());
	Buffer staging = Buffer::forStaging(context, rawBytes);

	context.immediateSubmit([&](vk::raii::CommandBuffer const& cmd)
	{
		cmd.copyBuffer(*staging.getHandle(), *inputGaussians.getHandle(), vk::BufferCopy
		{
			.srcOffset = 0,
			.dstOffset = 0,
			.size      = rawBytes.size_bytes()
		});
	});
}

void SplatComputePipeline::recordCompute(FeatureFrame const& frame) const
{
	recordCompute(frame.commandBuffer, frame.frameSet, activeGaussianCount);
}

void SplatComputePipeline::recordCompute(vk::raii::CommandBuffer const& cmd, vk::DescriptorSet frameSet, uint32_t numGaussians) const
{
	// 1. Reset DrawIndirectCommand: vertexCount = 6, instanceCount = 0, firstVertex = 0, firstInstance = 0
	DrawIndirectCommand const resetCmd{};
	cmd.updateBuffer<DrawIndirectCommand>(*indirectBuffer.getHandle(), 0, resetCmd);

	if (numGaussians == 0)
	{
		return;
	}

	memoryBarrier(cmd, MemoryDependency
	{
		.srcStage  = vk::PipelineStageFlagBits2::eTransfer,
		.srcAccess = vk::AccessFlagBits2::eTransferWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eComputeShader,
		.dstAccess = vk::AccessFlagBits2::eShaderStorageRead | vk::AccessFlagBits2::eShaderStorageWrite
	});

	// 2. Projection, culling, SH0-3 evaluation, and atomic compaction
	projectPipeline.bind(cmd);
	std::array<vk::DescriptorSet, 2> sets = { frameSet, *set1Descriptor };
	projectPipeline.bindDescriptorSets(cmd, sets, 0);

	SplatComputePushConstants const pc{ .numGaussians = numGaussians };
	cmd.pushConstants<SplatComputePushConstants>(*projectPipeline.getLayout(), vk::ShaderStageFlagBits::eCompute, 0, pc);

	uint32_t const groupCount = (numGaussians + 255) / 256;
	cmd.dispatch(groupCount, 1, 1);

	// Synchronize project.slang writes before vrdxCmdSort copies indirectBuffer.instanceCount (transfer)
	// and reads sortKeysBuffer / sortValuesBuffer (compute).
	memoryBarrier(cmd, MemoryDependency
	{
		.srcStage  = vk::PipelineStageFlagBits2::eComputeShader,
		.srcAccess = vk::AccessFlagBits2::eShaderStorageWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eTransfer | vk::PipelineStageFlagBits2::eComputeShader,
		.dstAccess = vk::AccessFlagBits2::eTransferRead | vk::AccessFlagBits2::eShaderStorageRead
	});

	// 3. Indirect key-value GPU Radix Sort over surviving [0 .. instanceCount - 1] splats
	VrdxSortInfo const sortInfo
	{
		.elementCount       = numGaussians,
		.elementCountBuffer = *indirectBuffer.getHandle(),
		.elementCountOffset = offsetof(DrawIndirectCommand, instanceCount),
		.keysBuffer         = *sortKeysBuffer.getHandle(),
		.keysOffset         = 0,
		.valuesBuffer       = *sortValuesBuffer.getHandle(),
		.valuesOffset       = 0,
		.storageBuffer      = *sortStorageBuffer.getHandle(),
		.storageOffset      = 0,
		.queryPool          = VK_NULL_HANDLE,
		.query              = 0
	};
	vrdxCmdSort(*cmd, sorter, &sortInfo);
}
