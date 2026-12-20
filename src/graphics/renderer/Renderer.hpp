#pragma once

#include "graphics/gpu/DepthBuffer.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/renderer/FrameProfiler.hpp"
#include "graphics/renderer/FrameUniformSets.hpp"
#include "graphics/renderer/FrameUniforms.hpp"
#include "graphics/vulkan/RenderContext.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"

// Owns the frame's structure (uniforms, depth buffer, phase order and the barriers between phases)
// and calls a FrameRecorder in each phase. It knows no feature: which features exist and what each
// phase draws is up to the recorder. The RenderContext decides when a frame happens.
class Renderer
{
public:
	// Uses the render context's swapchain format and frame count; it is not kept.
	Renderer(VulkanContext const& context, RenderContext const& renderContext);

	// no move semantics
	Renderer(Renderer const&) = delete;
	Renderer& operator=(Renderer const&) = delete;
	Renderer(Renderer&&) = delete;
	Renderer& operator=(Renderer&&) = delete;

	// What features are built with. Features must be destroyed before the renderer.
	FeatureSetup const& getFeatureSetup() const { return featureSetup; }

	// Times the whole frame as "Frame"; the recorder opens one scope per feature inside it.
	FrameProfiler&       getProfiler() { return profiler; }
	FrameProfiler const& getProfiler() const { return profiler; }

	void draw(Frame const& frame, FrameUniforms const& uniforms, FrameRecorder& recorder);
	void onSwapchainRecreated(Swapchain const& swapchain);

private:
	void beginRendering(Frame const& frame);

	DepthBuffer      depthBuffer;
	FrameUniformSets frameUniformSets;
	FrameProfiler    profiler;

	// Declared after depthBuffer and frameUniformSets: it is built from them.
	FeatureSetup featureSetup;
};
