#pragma once

#include "graphics/gpu/DepthBuffer.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/renderer/FrameProfiler.hpp"
#include "graphics/renderer/FrameUniformSets.hpp"
#include "graphics/vulkan/RenderContext.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "map/MapScene.hpp"
#include "map/render/MapRenderer.hpp"
#include "scene/Camera.hpp"
#include "splat/SplatTypes.hpp"
#include "splat/render/SplatRenderer.hpp"
#include "ui/UiContext.hpp"
#include "ui/render/UiRenderer.hpp"

#include <span>

// What the renderer draws. The features upload what they need; nothing here is kept.
struct RendererScene
{
	MapScene const&           map;
	MapRendererConfig         mapConfig;
	std::span<Gaussian const> splats;            // Uploaded once; may be empty.

	// Off: loaded but not drawn. Both can be toggled in the UI.
	bool drawMap    = true;
	bool drawSplats = true;
};

// Owns the frame resources (uniforms in set 0, depth buffer, profiler) and every feature, and
// records a frame: compute pass, then one graphics pass with the opaque, blended and overlay draws.
// draw() lists the whole frame in order. Adding a feature means a member here and a call in draw().
// The RenderContext decides when a frame happens.
class Renderer
{
public:
	// The UiContext must outlive this; it is not kept. Neither is the render context: its swapchain
	// format and frame count are read here.
	Renderer(VulkanContext const& context, RenderContext const& renderContext, UiContext const& ui,
	         RendererScene const& scene);

	// no move semantics
	Renderer(Renderer const&) = delete;
	Renderer& operator=(Renderer const&) = delete;
	Renderer(Renderer&&) = delete;
	Renderer& operator=(Renderer&&) = delete;

	void draw(Frame const& frame, Camera const& camera);
	void onSwapchainRecreated(Swapchain const& swapchain);

	// The features' debug widgets, in one UI window. Call between UiContext::beginFrame() and endFrame().
	void buildUi();

private:
	void beginRendering(Frame const& frame);
	void buildTimingsTable() const;

	DepthBuffer      depthBuffer;
	FrameUniformSets frameUniformSets;
	FrameProfiler    profiler;

	// Declared after depthBuffer and frameUniformSets: it is built from them.
	FeatureSetup featureSetup;

	// Declared after the frame resources, so features are destroyed before the resources they use.
	MapRenderer   map;
	SplatRenderer splats;
	UiRenderer    ui;

	bool drawMap;
	bool drawSplats;  // Off also skips the splat compute pass.
};
