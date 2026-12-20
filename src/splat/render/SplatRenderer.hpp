#pragma once

#include "graphics/gpu/Pipeline.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "splat/SplatTypes.hpp"
#include "splat/compute/SplatComputePipeline.hpp"

#include <cstdint>
#include <span>

// Draws the gaussian splats: projection and depth sort in the renderer's compute pass
// (SplatComputePipeline), then camera-facing billboards in the blended phase, back to front, depth
// tested against the opaque meshes without writing depth, blended with premultiplied alpha.
class SplatRenderer
{
public:
	SplatRenderer(VulkanContext const& context, FeatureSetup const& setup, std::span<Gaussian const> gaussians);

	SplatRenderer(SplatRenderer const&) = delete;
	SplatRenderer& operator=(SplatRenderer const&) = delete;
	SplatRenderer(SplatRenderer&&) = delete;
	SplatRenderer& operator=(SplatRenderer&&) = delete;

	void upload(VulkanContext const& context, std::span<Gaussian const> gaussians);

	void recordCompute(FeatureFrame const& frame) const;
	void recordBlended(FeatureFrame const& frame) const;

	// Debug widgets in the current ImGui window: the uploaded gaussian count.
	void buildUi() const;

	uint32_t getGaussianCount() const { return computePipeline.getUploadedCount(); }

private:
	SplatComputePipeline computePipeline;

	vk::raii::DescriptorSetLayout renderSetLayout      = nullptr;
	vk::raii::DescriptorPool      renderDescriptorPool = nullptr;
	vk::raii::DescriptorSet       renderSet            = nullptr;

	Pipeline renderPipeline;
};
