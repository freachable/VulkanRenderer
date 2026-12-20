#include "Renderer.hpp"

#include "graphics/vulkan/Barriers.hpp"

namespace
{
	// Execution only (write-after-read): the previous frame may still read what compute overwrites,
	// so compute buffers do not need one copy per frame in flight.
	constexpr MemoryDependency previousFrameReadsBeforeCompute
	{
		.srcStage  = vk::PipelineStageFlagBits2::eDrawIndirect | vk::PipelineStageFlagBits2::eVertexShader | vk::PipelineStageFlagBits2::eFragmentShader,
		.srcAccess = vk::AccessFlagBits2::eNone,
		.dstStage  = vk::PipelineStageFlagBits2::eComputeShader,
		.dstAccess = vk::AccessFlagBits2::eNone
	};

	constexpr MemoryDependency computeWritesBeforeGraphics
	{
		.srcStage  = vk::PipelineStageFlagBits2::eComputeShader,
		.srcAccess = vk::AccessFlagBits2::eShaderStorageWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eDrawIndirect | vk::PipelineStageFlagBits2::eVertexShader | vk::PipelineStageFlagBits2::eFragmentShader,
		.dstAccess = vk::AccessFlagBits2::eIndirectCommandRead | vk::AccessFlagBits2::eShaderStorageRead
	};
}

Renderer::Renderer(VulkanContext const& context, RenderContext const& renderContext)
	: depthBuffer(context, renderContext.getSwapchain().getExtent())
	, frameUniformSets(context, renderContext.getFramesInFlight())
	, profiler(context, renderContext.getFramesInFlight())
	, featureSetup
	{
		.formats        = { .color = renderContext.getSwapchain().getSurfaceFormat().format, .depth = depthBuffer.getFormat() },
		.framesInFlight = renderContext.getFramesInFlight(),
		.frameSetLayout = frameUniformSets.getLayout()
	}
{
}

void Renderer::onSwapchainRecreated(Swapchain const& swapchain)
{
	depthBuffer.recreate(swapchain.getExtent());
}

void Renderer::draw(Frame const& frame, FrameUniforms const& uniforms, FrameRecorder& recorder)
{
	// RenderContext::beginFrame() has waited for this frame slot's fence, so its old timings are ready.
	profiler.beginFrame(frame.commandBuffer, frame.frameIndex);

	FeatureFrame const featureFrame
	{
		.commandBuffer = frame.commandBuffer,
		.frameIndex    = frame.frameIndex,
		.extent        = frame.extent,
		.frameSet      = frameUniformSets.write(frame.frameIndex, uniforms),
		.uniforms      = uniforms
	};

	auto const frameScope = profiler.scope(featureFrame, "Frame");

	memoryBarrier(frame.commandBuffer, previousFrameReadsBeforeCompute);
	recorder.recordCompute(featureFrame);
	memoryBarrier(frame.commandBuffer, computeWritesBeforeGraphics);

	beginRendering(frame);
	recorder.recordOpaque(featureFrame);
	recorder.recordBlended(featureFrame);
	recorder.recordOverlay(featureFrame);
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
