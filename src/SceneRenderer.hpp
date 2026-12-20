#pragma once

#include "graphics/renderer/Feature.hpp"
#include "graphics/renderer/Renderer.hpp"
#include "graphics/vulkan/RenderContext.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "map/MapScene.hpp"
#include "map/render/MapRenderer.hpp"
#include "scene/Camera.hpp"
#include "ui/UiContext.hpp"
#include "ui/render/UiRenderer.hpp"

// What the scene renderer draws. The features upload what they need; nothing here is kept.
struct RendererScene
{
	MapScene const&   map;
	MapRendererConfig mapConfig;
};

// The application's renderer: owns the Renderer (the frame's structure) and every feature, and
// says what each phase draws. Adding a feature means adding it here, not in the Renderer.
class SceneRenderer : private FrameRecorder
{
public:
	// The UiContext must outlive this; it is not kept.
	SceneRenderer(VulkanContext const& context, RenderContext const& renderContext, UiContext const& ui,
	              RendererScene const& scene);

	// no move semantics
	SceneRenderer(SceneRenderer const&) = delete;
	SceneRenderer& operator=(SceneRenderer const&) = delete;
	SceneRenderer(SceneRenderer&&) = delete;
	SceneRenderer& operator=(SceneRenderer&&) = delete;

	void draw(Frame const& frame, Camera const& camera);
	void onSwapchainRecreated(Swapchain const& swapchain);

	// The features' debug widgets, in one UI window. Call between UiContext::beginFrame() and endFrame().
	void buildUi();

private:
	// Each feature call is a profiler scope named after the feature.
	void recordOpaque(FeatureFrame const& frame) override;
	void recordOverlay(FeatureFrame const& frame) override;

	void buildTimingsTable() const;

	Renderer renderer;

	// Declared after the renderer, so features are destroyed before the frame resources they use.
	MapRenderer map;
	UiRenderer  ui;
};
