#include "UiRenderer.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

#include <imgui.h>
#include <imgui_impl_vulkan.h>

namespace
{
	// Combined image samplers in the backend's own descriptor pool: one per texture the UI shows
	// (the font atlas, plus any image passed to ImGui::Image).
	constexpr uint32_t uiTextureCount = 16;

	void checkResult(VkResult result)
	{
		if (result < 0)
		{
			throw std::runtime_error("ImGui Vulkan backend failed: " + vk::to_string(static_cast<vk::Result>(result)));
		}
	}
}

UiRenderer::UiRenderer(VulkanContext const& context, FeatureSetup const& setup, UiContext const& /*ui*/)
	: colorFormat(setup.formats.color)
{
	// The backend draws inside the renderer's pass, so its pipeline names the same attachments,
	// depth included, even though it does not use depth.
	VkPipelineRenderingCreateInfo const renderingInfo
	{
		.sType                   = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
		.colorAttachmentCount    = 1,
		.pColorAttachmentFormats = reinterpret_cast<VkFormat const*>(&colorFormat),
		.depthAttachmentFormat   = static_cast<VkFormat>(setup.formats.depth)
	};

	ImGui_ImplVulkan_InitInfo info{};
	info.ApiVersion          = vk::ApiVersion13; // The version VulkanContext requires of the device.
	info.Instance            = static_cast<VkInstance>(*context.getInstance());
	info.PhysicalDevice      = static_cast<VkPhysicalDevice>(*context.getPhysicalDevice());
	info.Device              = static_cast<VkDevice>(*context.getDevice());
	info.QueueFamily         = context.getGraphicsQueueFamilyIndex();
	info.Queue               = static_cast<VkQueue>(*context.getGraphicsQueue());
	info.DescriptorPoolSize  = uiTextureCount;
	// The backend cycles its vertex buffers over ImageCount rendered frames. The frame fences keep
	// at most framesInFlight frames on the GPU, so that many buffers are enough (the backend wants >= 2).
	info.MinImageCount       = std::max(setup.framesInFlight, 2u);
	info.ImageCount          = info.MinImageCount;
	info.UseDynamicRendering = true;
	info.PipelineInfoMain.PipelineRenderingCreateInfo = renderingInfo;
	info.CheckVkResultFn     = checkResult;

	if (!ImGui_ImplVulkan_Init(&info))
	{
		throw std::runtime_error("failed to initialize the ImGui Vulkan backend!");
	}
}

UiRenderer::~UiRenderer()
{
	ImGui_ImplVulkan_Shutdown();
}

void UiRenderer::recordOverlay(FeatureFrame const& frame)
{
	// Null until UiContext::endFrame() has run once.
	ImDrawData* drawData = ImGui::GetDrawData();
	if (drawData == nullptr)
	{
		return;
	}

	// Sets its own pipeline, viewport and scissor. Uploads changed textures (e.g. the font atlas)
	// with a separate one-off submit first.
	ImGui_ImplVulkan_RenderDrawData(drawData, static_cast<VkCommandBuffer>(*frame.commandBuffer));
}
