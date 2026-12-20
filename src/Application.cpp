#include "Application.hpp"
#include "assets/AssetPaths.hpp"
#include "splat/compute/SplatComputeSelfTest.hpp"
#include "splat/placement/FoliagePlacement.hpp"
#include "ui/StatsPanel.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>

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
	void placeCameraOverSplats(Camera& camera, splat::SplatBounds const& bounds)
	{
		glm::vec3 const center   = 0.5f * (bounds.min + bounds.max);
		float const     radius   = std::max(0.1f, 0.5f * glm::length(bounds.max - bounds.min));
		float const     distance = 1.15f * radius / std::sin(glm::radians(22.5f));

		camera.lookAt(center + glm::normalize(glm::vec3(1.0f, 1.0f, 0.7f)) * distance, center);
		camera.setMoveSpeed(radius / 2.0f);
		camera.setClipRange(0.01f * distance, 4.0f * distance);
	}

	// Moves the cloud so that it stands on the terrain at the map's center: the middle of its bounds
	// over (0, 0), the bottom of its bounds on the ground there.
	void placeOnMap(splat::LoadedSplatCloud& cloud, MapScene const& map)
	{
		if (!cloud.bounds.valid)
		{
			return;
		}

		glm::vec2 const center = 0.5f * (glm::vec2(cloud.bounds.min) + glm::vec2(cloud.bounds.max));
		float const     ground = sampleTerrainHeight(map.data, { 0.0f, 0.0f });
		glm::vec3 const offset(-center, ground - cloud.bounds.min.z);

		for (Gaussian& g : cloud.gaussians)
		{
			g.center += offset;
		}
		cloud.bounds.min += offset;
		cloud.bounds.max += offset;
	}

	// The --splat file, else the default file if there is one, else the synthetic cloud of random splats
	// (no file needed); placed on the map.
	splat::LoadedSplatCloud loadSplatFile(ApplicationConfig const& config, MapScene const& map)
	{
		std::filesystem::path const path = config.splatPath.value_or(AssetPaths::defaultGaussianPath());

		splat::LoadedSplatCloud cloud;
		std::string source;
		if (config.splatPath || std::filesystem::exists(path))
		{
			cloud  = splat::loadPly(path, config.splatLoad);
			source = path.string();
		}
		else
		{
			cloud.gaussians = splat::generateRandomSplats();
			source          = "the synthetic cloud (no .ply at " + path.string() + ")";

			// Its 80 m would be a speck on a map of a kilometer: scale it to a third of the map's size.
			splat::SplatBounds const bounds = splat::computeBounds(cloud.gaussians);
			glm::vec3 const extent = bounds.max - bounds.min;
			float const     scale  = std::max(map.data.size.x, map.data.size.y) / 3.0f
			                       / std::max({ extent.x, extent.y, extent.z });
			for (Gaussian& g : cloud.gaussians)
			{
				g.center *= scale;
				g.scale  *= scale;
			}
			cloud.bounds = splat::computeBounds(cloud.gaussians);
		}
		placeOnMap(cloud, map);

		glm::vec3 const size = cloud.bounds.max - cloud.bounds.min;
		std::cout << "[Splat] " << cloud.gaussians.size() << " gaussians from " << source
		          << ", " << size.x << " x " << size.y << " x " << size.z << " m, placed at the map's center\n";
		return cloud;
	}

	// The splat file plus the trees placed over the map's foliage areas.
	splat::LoadedSplatCloud loadSplats(ApplicationConfig const& config, MapScene const& map)
	{
		if (!config.loadSplats)
		{
			return {};
		}

		splat::LoadedSplatCloud cloud = loadSplatFile(config, map);

		if (config.foliageTemplates.empty())
		{
			return cloud;
		}

		std::vector<splat::FoliageTemplate> templates;
		for (std::filesystem::path const& path : config.foliageTemplates)
		{
			// Foliage templates are made Z-up, standing at the origin.
			templates.push_back({ splat::loadPly(path, { .sourceUp = splat::UpAxis::PosZ }).gaussians });
		}

		splat::FoliagePlacement placement = splat::placeFoliage(map.data, templates, { .density = config.foliageDensity });
		std::cout << "[Foliage] Placed " << placement.treeCount << " trees (" << placement.gaussians.size()
		          << " gaussians) in " << map.data.foliageAreas.size() << " foliage areas\n";

		cloud.gaussians.insert(cloud.gaussians.end(), placement.gaussians.begin(), placement.gaussians.end());
		cloud.bounds = splat::computeBounds(cloud.gaussians);
		return cloud;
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
