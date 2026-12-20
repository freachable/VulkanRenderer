#pragma once

#include "graphics/gpu/Buffer.hpp"
#include "graphics/gpu/Pipeline.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "splat/SplatTypes.hpp"

#include <cstdint>
#include <span>

struct VrdxSorter_T;
using VrdxSorter = VrdxSorter_T*;

class SplatComputePipeline
{
public:
	SplatComputePipeline(VulkanContext const& context, vk::DescriptorSetLayout frameSetLayout, uint32_t maxGaussians);
	~SplatComputePipeline();

	SplatComputePipeline(SplatComputePipeline const&) = delete;
	SplatComputePipeline& operator=(SplatComputePipeline const&) = delete;
	SplatComputePipeline(SplatComputePipeline&&) = delete;
	SplatComputePipeline& operator=(SplatComputePipeline&&) = delete;

	// Uploads CPU Gaussian array (from P3's .ply loader or synthetic test data) to Set 1 Binding 0.
	void upload(VulkanContext const& context, std::span<Gaussian const> gaussians);

	// Records indirect-reset -> project.slang -> vk_radix_sort (back-to-front) using FeatureFrame.
	void recordCompute(FeatureFrame const& frame) const;

	// Low-level recording overload (used by recordCompute(FeatureFrame) and standalone tests).
	void recordCompute(vk::raii::CommandBuffer const& cmd, vk::DescriptorSet frameSet, uint32_t numGaussians) const;

	// Outputs consumed by P3's billboard graphics pass (recordBlended):
	vk::Buffer getProjectedBuffer() const { return *projectedBuffer.getHandle(); }
	vk::Buffer getSortedIndicesBuffer() const { return *sortValuesBuffer.getHandle(); }
	vk::Buffer getIndirectBuffer() const { return *indirectBuffer.getHandle(); }
	uint32_t   getUploadedCount() const { return activeGaussianCount; }
	uint32_t   getMaxGaussians() const { return maxGaussians; }

private:
	uint32_t maxGaussians        = 0;
	uint32_t activeGaussianCount = 0;

	// GPU buffers (Set 1 bindings 0..4 + radix sort scratch storage)
	Buffer inputGaussians;    // binding 0: Gaussian[]
	Buffer projectedBuffer;   // binding 1: ProjectedSplat2D[]
	Buffer indirectBuffer;    // binding 2: DrawIndirectCommand (eIndirectBuffer)
	Buffer sortKeysBuffer;    // binding 3: uint32_t[] (~asuint(viewDepth))
	Buffer sortValuesBuffer;  // binding 4: uint32_t[] (compacted splat slot indices)
	Buffer sortStorageBuffer; // internal scratch buffer for vk_radix_sort

	vk::raii::DescriptorSetLayout set1Layout     = nullptr;
	vk::raii::DescriptorPool      descriptorPool = nullptr;
	vk::raii::DescriptorSet       set1Descriptor = nullptr;

	Pipeline   projectPipeline;
	VrdxSorter sorter = nullptr;
};
