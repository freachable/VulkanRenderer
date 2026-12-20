#include "Application.hpp"

#include "assets/AssetPaths.hpp"
#include "splat/compute/SplatComputeSelfTest.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <optional>
#include <utility>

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
			vk::KHRPushDescriptorExtensionName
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

	splat::LoadedSplatCloud loadInitialSplatCloud(AppConfig const& config)
	{
		if (config.skipSceneLoad)
		{
			return {};
		}

		splat::PlyLoadOptions const loadOptions
		{
			.sourceUp = config.splatUp,
			.scale    = config.splatScale
		};

		if (config.splatPath)
		{
			splat::LoadedSplatCloud cloud = splat::loadPly(*config.splatPath, loadOptions);
			std::cout << "[Splat] Loaded " << cloud.gaussians.size() << " gaussians from " << config.splatPath->string() << '\n';
			return cloud;
		}

		std::filesystem::path const defaultPath = AssetPaths::defaultGaussianPath();
		if (std::filesystem::exists(defaultPath))
		{
			splat::LoadedSplatCloud cloud = splat::loadPly(defaultPath, loadOptions);
			std::cout << "[Splat] Loaded " << cloud.gaussians.size() << " gaussians from " << defaultPath.string() << '\n';
			return cloud;
		}

		splat::SyntheticCloud synthetic = splat::generateSyntheticCloud(10000);
		splat::SplatBounds const bounds = splat::computeBounds(synthetic.gaussians);
		std::cout << "[Splat] No .ply found at " << defaultPath.string()
		          << "; using synthetic fallback (" << synthetic.gaussians.size() << " gaussians).\n";
		return splat::LoadedSplatCloud
		{
			.gaussians = std::move(synthetic.gaussians),
			.bounds    = bounds
		};
	}
}

Application::Application(AppConfig const& config)
	: window({ .width = WIDTH, .height = HEIGHT, .title = "Vulkan" })
	, vulkanContext(createVulkanContext(window))
	, renderContext(createRenderContext(vulkanContext, window))
	, initialCloud(loadInitialSplatCloud(config))
	, renderer(vulkanContext, renderContext, initialCloud.gaussians, config.showDemo)
{
	if (!config.showDemo && initialCloud.bounds.valid)
	{
		camera.frameBounds(initialCloud.bounds.min, initialCloud.bounds.max);
	}

	// GPU upload is complete inside Renderer; release CPU-side Gaussians.
	initialCloud.gaussians.clear();
	initialCloud.gaussians.shrink_to_fit();

	// The renderer only gets a const RenderContext, so the callback is wired up here.
	renderContext.setOnSwapchainRecreated([this](Swapchain const& swapchain)
	{
		renderer.onSwapchainRecreated(swapchain);
	});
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

		camera.update(window, dt);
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
