#pragma once

#include "graphics/renderer/Feature.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "ui/UiContext.hpp"

// Draws the ImGui frame that UiContext::endFrame() built, in the renderer's overlay phase: last in
// the graphics pass, over everything else, without depth. Wraps ImGui's Vulkan backend, which keeps
// its own pipeline, descriptor pool, font texture and per-frame vertex buffers.
class UiRenderer
{
public:
	// The backend attaches to the ImGui context, so taking the UiContext makes the order explicit:
	// it must exist before this is created and outlive it. It is not kept.
	UiRenderer(VulkanContext const& context, FeatureSetup const& setup, UiContext const& ui);
	~UiRenderer();

	// The backend is global state, so there is one UiRenderer and it stays put.
	UiRenderer(UiRenderer const&) = delete;
	UiRenderer& operator=(UiRenderer const&) = delete;
	UiRenderer(UiRenderer&&) = delete;
	UiRenderer& operator=(UiRenderer&&) = delete;

	void recordOverlay(FeatureFrame const& frame);

private:
	// The backend's pipeline info points at it.
	vk::Format colorFormat;
};
