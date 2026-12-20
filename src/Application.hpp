#pragma once

#include "Renderer.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "graphics/vulkan/RenderContext.hpp"
#include "map/MapScene.hpp"
#include "map/render/MapRenderer.hpp"
#include "platform/Window.hpp"
#include "scene/Camera.hpp"
#include "splat/io/PlyLoader.hpp"
#include "ui/UiContext.hpp"

#include <filesystem>
#include <optional>
#include <vector>

// Set from the command line, see main.cpp.
struct ApplicationConfig
{
	std::filesystem::path mapDirectory;
	MapRendererConfig     mapConfig;
	bool                  drawMap = true;  // Off: not drawn at first, and the camera frames the splats instead of the map.

	// Default: AssetPaths::defaultGaussianPath() if it exists, else no splats.
	std::optional<std::filesystem::path> splatPath;
	splat::PlyLoadOptions                splatLoad;
	bool                                 loadSplats = true;  // Off for the GPU self-tests.

	// Trees or bushes (Z-up .ply, standing at the origin) scattered over the map's foliage areas,
	// added to the splats. Empty: no foliage.
	std::vector<std::filesystem::path> foliageTemplates;
	float                              foliageDensity = 1.0f;
};

class Application
{
public:
#ifdef NDEBUG
	static constexpr bool enableValidationLayers = false;
#else
	static constexpr bool enableValidationLayers = true;
#endif

	// Throws if the map or the splat file cannot be loaded.
	explicit Application(ApplicationConfig const& config);

	// Members hold references to each other (e.g. renderContext -> vulkanContext), so the object stays put.
	Application(Application const&) = delete;
	Application& operator=(Application const&) = delete;
	Application(Application&&) = delete;
	Application& operator=(Application&&) = delete;

	void run();

	// For the GPU self-tests in main.cpp, which run instead of run().
	VulkanContext const& getVulkanContext() const { return vulkanContext; }

private:
	void drawFrame();


	// Loaded first, so a bad map or splat file fails before a window opens. The map is kept on the CPU
	// for scene queries (heights, foliage areas); the renderer uploads what it draws. The gaussians are
	// released after the upload, their bounds are kept.
	MapScene                map;
	splat::LoadedSplatCloud splats;

	Window        window;
	UiContext     ui;
	VulkanContext vulkanContext;
	RenderContext renderContext;
	Renderer      renderer;
	Camera        camera;
};
