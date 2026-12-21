#include "Application.hpp"
#include "ui/StatsPanel.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>

namespace
{
	constexpr uint32_t WIDTH = 1280;
	constexpr uint32_t HEIGHT = 720;
	constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 2;

	VulkanContext createVulkanContext(Window const& window)
	{
		constexpr std::array<char const*, 2> requiredDeviceExtensions =
		{
			vk::KHRSwapchainExtensionName,
			vk::KHRPushDescriptorExtensionName  // vk_radix_sort (splat depth sort)
		};

		return VulkanContext(VulkanContextConfig
		{
			.enableValidation           = Application::enableValidationLayers,
			.requiredInstanceExtensions = window.getRequiredInstanceExtensions(),
			.requiredDeviceExtensions   = requiredDeviceExtensions,
			.createSurface              = [&window](VkInstance instance) { 
				return window.createSurface(instance); 
			}
		});
	}

	RenderContext createRenderContext(VulkanContext const& context, Window& window)
	{
		return RenderContext(context, RenderContextConfig
		{
			.framesInFlight    = MAX_FRAMES_IN_FLIGHT,
			.getDrawableExtent = [&window] { 
				return window.waitForDrawableExtent(); 
			}
		});
	}

	// Above the map's south-west corner, looking at its center, with speed and clip planes for its size.
	// South-west of the center and above the roofs, looking at the center (where the splats stand).
	// Relative to the map's size and lowest ground: on the sample map (1024 m, ground from about 4.1 m) it is
	// (-272.5, -246.4, 120.7).
	void placeCameraOverMap(Camera& camera, MapScene const& map)
	{
		glm::vec2 const size   = map.data.size;
		float const     extent = std::max(size.x, size.y);
		float const     top    = highestPoint(map);

		std::vector<float> const& heights = map.data.heightField.heights;
		float const ground = heights.empty() ? 0.0f : *std::ranges::min_element(heights);

		glm::vec3 const position(-0.26611f * size.x, -0.24063f * size.y, ground + 0.11386f * extent);
		camera.lookAt(position, { 0.0f, 0.0f, top * 0.25f });
		camera.setMoveSpeed(extent / 10.0f);
		camera.setClipRange(0.5f, 4.0f * extent);
	}

	// From above and to the side, far enough that the whole cloud fits in the field of view.
	void placeCameraOverSplats(Camera& camera, SplatBounds const& bounds)
	{
		glm::vec3 const center   = 0.5f * (bounds.min + bounds.max);
		float const     radius   = std::max(0.1f, 0.5f * glm::length(bounds.max - bounds.min));
		float const     distance = 1.15f * radius / std::sin(glm::radians(22.5f));

		camera.lookAt(center + glm::normalize(glm::vec3(1.0f, 1.0f, 0.7f)) * distance, center);
		camera.setMoveSpeed(radius / 2.0f);
		camera.setClipRange(0.01f * distance, 4.0f * distance);
	}

	// The --splat file, else the default file if there is one, else the synthetic cloud at a third of the
	// map's size; standing on the terrain at the map's center.
	SplatScene loadSplats(ApplicationConfig const& config, MapScene const& map)
	{
		SplatScene scene = loadSplatScene(
		{
			.file          = config.splatPath,
			.ply           = config.splatLoad,
			.syntheticSize = std::max(map.data.size.x, map.data.size.y) / 3.0f
		});
		placeOnGround(scene, { 0.0f, 0.0f, sampleTerrainHeight(map.data, { 0.0f, 0.0f }) });

		glm::vec3 const size = scene.bounds.max - scene.bounds.min;
		std::cout << "[Splat] " << scene.gaussians.size() << " gaussians from " << scene.source
		          << ", " << size.x << " x " << size.y << " x " << size.z << " m, placed at the map's center\n";
		return scene;
	}
}

Application::Application(ApplicationConfig const& config)
	: map(loadMapScene(config.mapDirectory))
	, splats(loadSplats(config, map))
	, window({ .width = WIDTH, .height = HEIGHT, .title = "Vulkan" })
	, ui(window)
	, vulkanContext(createVulkanContext(window))
	, renderContext(createRenderContext(vulkanContext, window))
	, renderer(vulkanContext, renderContext, ui,
	           { .map = map, .mapConfig = config.mapConfig, .splats = splats.gaussians, .drawMap = config.drawMap })
{
	// The renderer only gets a const RenderContext, so the callback is wired up here.
	renderContext.setOnSwapchainRecreated([this](Swapchain const& swapchain)
	{
		renderer.onSwapchainRecreated(swapchain);
	});

	if (!config.drawMap && splats.bounds.valid)
	{
		placeCameraOverSplats(camera, splats.bounds);
	}
	else
	{
		placeCameraOverMap(camera, map);
	}

	// The renderer has uploaded them.
	splats.gaussians.clear();
	splats.gaussians.shrink_to_fit();
}

void Application::run()
{
	auto lastTime = std::chrono::steady_clock::now();

	while (!window.shouldClose())
	{
		window.pollEvents();

		auto const now = std::chrono::steady_clock::now();
		float const dt = std::chrono::duration<float>(now - lastTime).count();
		lastTime = now;

		ui.beginFrame();
		camera.update(window, dt, ui.wantsMouse());
		// Looking only starts on a click outside the UI, so applying this from the next frame is enough.
		ui.setMouseEnabled(!camera.isLooking());
		buildStatsPanel(camera);
		renderer.buildUi();
		ui.endFrame();

		drawFrame();
	}

	vulkanContext.getDevice().waitIdle();
}

void Application::drawFrame()
{
	if (window.consumeResized())
	{
		renderContext.requestSwapchainRecreate();
	}

	std::optional<Frame> frame = renderContext.beginFrame();
	if (!frame)
	{
		return;
	}

	renderer.draw(*frame, camera);

	renderContext.endFrame(*frame);
}
