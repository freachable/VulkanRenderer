#pragma once

#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "graphics/vulkan/RenderContext.hpp"
#include "graphics/renderer/Renderer.hpp"
#include "platform/Window.hpp"
#include "scene/Camera.hpp"
#include "splat/io/PlyLoader.hpp"

#include <filesystem>
#include <optional>

struct AppConfig
{
	std::optional<std::filesystem::path> splatPath;
	bool                                 showDemo      = true;
	splat::UpAxis                        splatUp       = splat::UpAxis::NegY;
	float                                splatScale    = 1.0f;
	bool                                 skipSceneLoad = false;
};

class Application
{
public:
#ifdef NDEBUG
	static constexpr bool enableValidationLayers = false;
#else
	static constexpr bool enableValidationLayers = true;
#endif

	explicit Application(AppConfig const& config = {});

	// Members hold references to each other (e.g. renderContext -> vulkanContext), so the object stays put.
	Application(Application const&) = delete;
	Application& operator=(Application const&) = delete;
	Application(Application&&) = delete;
	Application& operator=(Application&&) = delete;

	void run();
	VulkanContext const& getVulkanContext() const { return vulkanContext; }

private:
	void drawFrame();


	Window                  window;
	VulkanContext           vulkanContext;
	RenderContext           renderContext;
	splat::LoadedSplatCloud initialCloud;
	Renderer                renderer;
	Camera                  camera;
};
