#pragma once

#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "graphics/vulkan/RenderContext.hpp"
#include "graphics/renderer/Renderer.hpp"
#include "map/MapScene.hpp"
#include "map/render/MapRenderer.hpp"
#include "platform/Window.hpp"
#include "scene/Camera.hpp"
#include "ui/UiContext.hpp"

#include <filesystem>

// Set from the command line, see main.cpp.
struct ApplicationConfig
{
	std::filesystem::path mapDirectory;
	MapRendererConfig     mapConfig;
};

class Application
{
public:
#ifdef NDEBUG
	static constexpr bool enableValidationLayers = false;
#else
	static constexpr bool enableValidationLayers = true;
#endif

	// Throws if the map cannot be loaded.
	explicit Application(ApplicationConfig const& config);

	// Members hold references to each other (e.g. renderContext -> vulkanContext), so the object stays put.
	Application(Application const&) = delete;
	Application& operator=(Application const&) = delete;
	Application(Application&&) = delete;
	Application& operator=(Application&&) = delete;

	void run();

private:
	void drawFrame();
	void buildUi();


	// Loaded first, so a bad map fails before a window opens. Kept on the CPU for scene queries
	// (heights, foliage areas); the renderer uploads what it draws.
	MapScene      map;

	Window        window;
	UiContext     ui;      // Before the renderer: its UiRenderer needs the ImGui context.
	VulkanContext vulkanContext;
	RenderContext renderContext;
	Renderer      renderer;
	Camera        camera;
};
