#include "Renderer.hpp"

#include "graphics/vulkan/Barriers.hpp"

#include <imgui.h>

namespace
{
	glm::vec3 const sunDirection = glm::normalize(glm::vec3(0.3f, 0.4f, 1.0f));

	// Execution only (write-after-read): the previous frame may still read what compute overwrites,
	// so compute buffers do not need one copy per frame in flight.
	constexpr MemoryDependency previousFrameReadsBeforeCompute
	{
		.srcStage  = vk::PipelineStageFlagBits2::eDrawIndirect | vk::PipelineStageFlagBits2::eVertexShader | vk::PipelineStageFlagBits2::eFragmentShader,
		.srcAccess = vk::AccessFlagBits2::eNone,
		.dstStage  = vk::PipelineStageFlagBits2::eTransfer | vk::PipelineStageFlagBits2::eComputeShader,
		.dstAccess = vk::AccessFlagBits2::eNone
	};

	constexpr MemoryDependency computeWritesBeforeGraphics
	{
		.srcStage  = vk::PipelineStageFlagBits2::eTransfer | vk::PipelineStageFlagBits2::eComputeShader,
		.srcAccess = vk::AccessFlagBits2::eTransferWrite | vk::AccessFlagBits2::eShaderStorageWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eDrawIndirect | vk::PipelineStageFlagBits2::eVertexShader | vk::PipelineStageFlagBits2::eFragmentShader,
		.dstAccess = vk::AccessFlagBits2::eIndirectCommandRead | vk::AccessFlagBits2::eShaderStorageRead
	};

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

Renderer::Renderer(VulkanContext const& context, RenderContext const& renderContext, UiContext const& uiContext,
                   RendererScene const& scene)
	: depthBuffer(context, renderContext.getSwapchain().getExtent())
	, frameUniformSets(context, renderContext.getFramesInFlight())
	, profiler(context, renderContext.getFramesInFlight())
	, featureSetup
	{
		.formats        = { .color = renderContext.getSwapchain().getSurfaceFormat().format, .depth = depthBuffer.getFormat() },
		.framesInFlight = renderContext.getFramesInFlight(),
		.frameSetLayout = frameUniformSets.getLayout()
	}
	, map(context, featureSetup, scene.map, scene.mapConfig)
	, splats(context, featureSetup, scene.splats)
	, ui(context, featureSetup, uiContext)
	, drawMap(scene.drawMap)
	, drawSplats(scene.drawSplats)
{
}

void Renderer::onSwapchainRecreated(Swapchain const& swapchain)
{
	depthBuffer.recreate(swapchain.getExtent());
}

// The whole frame, in order. Each feature call is a profiler scope named after the feature.
void Renderer::draw(Frame const& frame, Camera const& camera)
{
	// RenderContext::beginFrame() has waited for this frame slot's fence, so its old timings are ready.
	profiler.beginFrame(frame.commandBuffer, frame.frameIndex);

	FrameUniforms const uniforms = makeFrameUniforms(frame.extent, camera);

	FeatureFrame const featureFrame
	{
		.commandBuffer = frame.commandBuffer,
		.frameIndex    = frame.frameIndex,
		.extent        = frame.extent,
		.frameSet      = frameUniformSets.write(frame.frameIndex, uniforms),
		.uniforms      = uniforms
	};

	auto const frameScope = profiler.scope(featureFrame, "Frame");

	// Compute pass: splat projection and depth sort.
	memoryBarrier(frame.commandBuffer, previousFrameReadsBeforeCompute);
	if (drawSplats)
	{
		auto const scope = profiler.scope(featureFrame, "Splats (compute)");
		splats.recordCompute(featureFrame);
	}
	memoryBarrier(frame.commandBuffer, computeWritesBeforeGraphics);

	beginRendering(frame);

	// Opaque: depth test + write.
	if (drawMap)
	{
		auto const scope = profiler.scope(featureFrame, "Map");
		map.recordOpaque(featureFrame);
	}

	// Blended, after every opaque draw: depth test, no depth write.
	if (drawSplats)
	{
		auto const scope = profiler.scope(featureFrame, "Splats");
		splats.recordBlended(featureFrame);
	}

	// Overlay, last: over everything, no depth.
	{
		auto const scope = profiler.scope(featureFrame, "UI");
		ui.recordOverlay(featureFrame);
	}

	frame.commandBuffer.endRendering();
}

// beginFrame has begun the command buffer and put the image in eColorAttachmentOptimal;
// endFrame transitions it for presenting and ends the command buffer.
void Renderer::beginRendering(Frame const& frame)
{
	auto const& commandBuffer = frame.commandBuffer;

	Image const& depthImage = depthBuffer.getImage();

	// The depth image is shared by all frames in flight. Wait for the previous frame's depth writes,
	// then move it to the attachment layout; eUndefined discards the old contents, which get cleared anyway.
	transitionImage(commandBuffer, *depthImage.getHandle(), depthImage.getAspectMask(),
	{
		.oldLayout = vk::ImageLayout::eUndefined,
		.newLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal,
		.srcStage  = vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
		.srcAccess = vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
		.dstAccess = vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite
	});

	vk::ClearValue clearColor = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f);

	vk::RenderingAttachmentInfo attachmentInfo =
	{
		.imageView = frame.imageView,
		.imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
		.loadOp = vk::AttachmentLoadOp::eClear,
		.storeOp = vk::AttachmentStoreOp::eStore,
		.clearValue = clearColor
	};

	vk::RenderingAttachmentInfo depthAttachmentInfo =
	{
		.imageView = *depthImage.getView(),
		.imageLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal,
		.loadOp = vk::AttachmentLoadOp::eClear,
		.storeOp = vk::AttachmentStoreOp::eDontCare, // Nothing reads depth after the frame.
		.clearValue = vk::ClearDepthStencilValue(1.0f, 0) // 1.0 = far plane.
	};

	vk::RenderingInfo renderingInfo =
	{
		.renderArea =
		{
			.offset = { 0, 0 },
			.extent = frame.extent
		},
		.layerCount = 1,
		.colorAttachmentCount = 1,
		.pColorAttachments = &attachmentInfo,
		.pDepthAttachment = &depthAttachmentInfo
	};

	commandBuffer.beginRendering(renderingInfo);

	commandBuffer.setViewport(0, vk::Viewport(0.0f, static_cast<float>(frame.extent.height), static_cast<float>(frame.extent.width), -static_cast<float>(frame.extent.height), 0.0f, 1.0f));
	commandBuffer.setScissor(0, vk::Rect2D(vk::Offset2D(0, 0), frame.extent));
}

void Renderer::buildUi()
{
	ImGui::SetNextWindowPos({ 10.0f, 80.0f }, ImGuiCond_FirstUseEver);
	ImGui::Begin("Renderer", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::Checkbox("Draw map", &drawMap);
	ImGui::SameLine();
	ImGui::Checkbox("Draw splats", &drawSplats);

	if (ImGui::CollapsingHeader("Timings", ImGuiTreeNodeFlags_DefaultOpen))
	{
		buildTimingsTable();
	}

	if (ImGui::CollapsingHeader("Map", ImGuiTreeNodeFlags_DefaultOpen))
	{
		map.buildUi();
	}

	if (ImGui::CollapsingHeader("Splats", ImGuiTreeNodeFlags_DefaultOpen))
	{
		splats.buildUi();
	}

	ImGui::End();
}

// One row per profiler scope: "Frame" (the whole frame) first, then each feature inside it.
void Renderer::buildTimingsTable() const
{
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
