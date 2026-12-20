#include "SceneRenderer.hpp"

#include <imgui.h>

namespace
{
	glm::vec3 const sunDirection = glm::normalize(glm::vec3(0.3f, 0.4f, 1.0f));

	FrameUniforms makeFrameUniforms(vk::Extent2D extent, Camera const& camera)
	{
		float const width  = static_cast<float>(extent.width);
		float const height = static_cast<float>(extent.height);

		glm::mat4 const view = camera.getView();
		glm::mat4 const proj = camera.getProjection(width / height);

		return
		{
			.view         = view,
			.proj         = proj,
			.viewProj     = proj * view,
			.cameraPos    = glm::vec4(camera.getPosition(), 1.0f),
			// Focal length in pixels: the perspective matrix holds 1 / tan(fov / 2) on its diagonal.
			.viewport     = { width, height, proj[0][0] * width * 0.5f, proj[1][1] * height * 0.5f },
			.sunDirection = glm::vec4(sunDirection, 0.0f)
		};
	}
}

SceneRenderer::SceneRenderer(VulkanContext const& context, RenderContext const& renderContext, UiContext const& uiContext,
                             RendererScene const& scene)
	: renderer(context, renderContext)
	, map(context, renderer.getFeatureSetup(), scene.map, scene.mapConfig)
	, ui(context, renderer.getFeatureSetup(), uiContext)
{
}

void SceneRenderer::draw(Frame const& frame, Camera const& camera)
{
	renderer.draw(frame, makeFrameUniforms(frame.extent, camera), *this);
}

void SceneRenderer::onSwapchainRecreated(Swapchain const& swapchain)
{
	renderer.onSwapchainRecreated(swapchain);
}

void SceneRenderer::buildUi()
{
	ImGui::SetNextWindowPos({ 10.0f, 80.0f }, ImGuiCond_FirstUseEver);
	ImGui::Begin("Renderer", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	if (ImGui::CollapsingHeader("Timings", ImGuiTreeNodeFlags_DefaultOpen))
	{
		buildTimingsTable();
	}

	if (ImGui::CollapsingHeader("Map", ImGuiTreeNodeFlags_DefaultOpen))
	{
		map.buildUi();
	}

	ImGui::End();
}

// One row per profiler scope: "Frame" (the whole frame) first, then each feature inside it.
void SceneRenderer::buildTimingsTable() const
{
	FrameProfiler const& profiler = renderer.getProfiler();

	if (!ImGui::BeginTable("timings", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
	{
		return;
	}

	ImGui::TableSetupColumn("Scope");
	ImGui::TableSetupColumn("CPU ms");
	ImGui::TableSetupColumn("GPU ms");
	ImGui::TableHeadersRow();

	for (ProfileTiming const& timing : profiler.getTimings())
	{
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(timing.name.c_str());
		ImGui::TableNextColumn();
		ImGui::Text("%6.3f", timing.cpuMs);
		ImGui::TableNextColumn();
		if (timing.gpuMs >= 0.0f)
		{
			ImGui::Text("%6.3f", timing.gpuMs);
		}
		else
		{
			ImGui::TextDisabled("n/a");
		}
	}

	ImGui::EndTable();

	ImGui::TextDisabled("Averaged over %u frames. %s", FrameProfiler::framesPerAverage,
		profiler.hasGpuTimestamps() ? "GPU times per feature are approximate." : "This GPU queue has no timestamps.");
}

void SceneRenderer::recordOpaque(FeatureFrame const& frame)
{
	auto const scope = renderer.getProfiler().scope(frame, "Map");
	map.recordOpaque(frame);
}

void SceneRenderer::recordOverlay(FeatureFrame const& frame)
{
	auto const scope = renderer.getProfiler().scope(frame, "UI");
	ui.recordOverlay(frame);
}
