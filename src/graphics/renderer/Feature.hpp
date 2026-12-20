#pragma once

#include "graphics/gpu/Pipeline.hpp"
#include "graphics/renderer/FrameUniforms.hpp"
#include "graphics/vulkan/Vulkan.hpp"

#include <cstdint>

// What a feature gets when it is built, to create its pipelines and per-frame resources.
struct FeatureSetup
{
	RenderTargetFormats     formats;
	uint32_t                framesInFlight;
	vk::DescriptorSetLayout frameSetLayout; // set 0
};

// What a feature gets in each record call (Renderer::draw()). Only valid during that call.
struct FeatureFrame
{
	vk::raii::CommandBuffer const& commandBuffer;
	uint32_t                       frameIndex;
	vk::Extent2D                   extent;
	vk::DescriptorSet              frameSet;
	FrameUniforms const&           uniforms;
};
