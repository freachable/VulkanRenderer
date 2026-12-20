#include "Application.hpp"
#include "ui/StatsPanel.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace
{
	constexpr uint32_t WIDTH = 1280;
	constexpr uint32_t HEIGHT = 720;
	constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 2;

	VulkanContext createVulkanContext(Window const& window)
	{
		constexpr std::array<char const*, 1> requiredDeviceExtensions =
		{
			vk::KHRSwapchainExtensionName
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
	void placeCameraOverMap(Camera& camera, MapScene const& map)
	{
		glm::vec2 const size   = map.data.size;
		float const     extent = std::max(size.x, size.y);
		float const     top    = highestPoint(map);

		camera.lookAt({ -0.45f * size.x, -0.45f * size.y, top + 0.35f * extent }, { 0.0f, 0.0f, top * 0.25f });
		camera.setMoveSpeed(extent / 10.0f);
		camera.setClipRange(0.5f, 4.0f * extent);
	}
}

Application::Application(ApplicationConfig const& config)
	: map(loadMapScene(config.mapDirectory))
	, window({ .width = WIDTH, .height = HEIGHT, .title = "Vulkan" })
	, ui(window)
	, vulkanContext(createVulkanContext(window))
	, renderContext(createRenderContext(vulkanContext, window))
	, renderer(vulkanContext, renderContext, ui, { .map = map, .mapConfig = config.mapConfig })
{
	// The renderer only gets a const RenderContext, so the callback is wired up here.
	renderContext.setOnSwapchainRecreated([this](Swapchain const& swapchain)
	{
		renderer.onSwapchainRecreated(swapchain);
	});

	placeCameraOverMap(camera, map);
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
