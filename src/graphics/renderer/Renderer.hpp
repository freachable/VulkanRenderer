#pragma once

#include "graphics/gpu/DepthBuffer.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/renderer/FrameUniformSets.hpp"
#include "graphics/vulkan/RenderContext.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "map/MapScene.hpp"
#include "map/render/MapRenderer.hpp"
#include "scene/Camera.hpp"
#include "ui/render/UiRenderer.hpp"

// What the renderer draws. The features upload what they need; nothing here is kept.
struct RendererScene
{
	MapScene const&   map;
	MapRendererConfig mapConfig;
};

// Owns the frame's structure (uniforms, depth buffer, phase order and the barriers between phases)
// and calls each feature in its phase. The RenderContext decides when a frame happens.
class Renderer
{
public:
	// Uses the render context's swapchain format and frame count; it is not kept.
	Renderer(VulkanContext const& context, RenderContext const& renderContext, RendererScene const& scene);

	// no move semantics
	Renderer(Renderer const&) = delete;
	Renderer& operator=(Renderer const&) = delete;
	Renderer(Renderer&&) = delete;
	Renderer& operator=(Renderer&&) = delete;

	void draw(Frame const& frame, Camera const& camera);
	void onSwapchainRecreated(Swapchain const& swapchain);

private:
	void beginRendering(Frame const& frame);

	DepthBuffer      depthBuffer;
	FrameUniformSets frameUniformSets;

	// Declared after depthBuffer and frameUniformSets: it is built from them.
	FeatureSetup featureSetup;

	// Declared last, so features are destroyed before the frame resources they use.
	MapRenderer map;
	UiRenderer  ui;
};
