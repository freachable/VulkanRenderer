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

// What a feature gets in each phase call. Only valid during that call.
struct FeatureFrame
{
	vk::raii::CommandBuffer const& commandBuffer;
	uint32_t                       frameIndex;
	vk::Extent2D                   extent;
	vk::DescriptorSet              frameSet;
	FrameUniforms const&           uniforms;
};

// Called by Renderer::draw() once per phase, in this order:
//   recordCompute  before the graphics pass, between the barriers that guard compute writes
//   recordOpaque   in the graphics pass, depth test + write
//   recordBlended  in the graphics pass, after every opaque draw
//   recordOverlay  in the graphics pass, last (UI)
// Implemented once by whoever owns the features (SceneRenderer), which calls each feature in its
// phase. The features themselves stay plain classes. A phase with nothing to draw needs no override.
class FrameRecorder
{
public:
	virtual void recordCompute(FeatureFrame const& /*frame*/) {}
	virtual void recordOpaque(FeatureFrame const& /*frame*/) {}
	virtual void recordBlended(FeatureFrame const& /*frame*/) {}
	virtual void recordOverlay(FeatureFrame const& /*frame*/) {}

protected:
	~FrameRecorder() = default;
};
