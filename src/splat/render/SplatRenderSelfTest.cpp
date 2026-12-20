#include "splat/render/SplatRenderSelfTest.hpp"

#include "graphics/gpu/Buffer.hpp"
#include "graphics/gpu/Image.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/renderer/FrameUniformSets.hpp"
#include "graphics/renderer/FrameUniforms.hpp"
#include "graphics/vulkan/Barriers.hpp"
#include "splat/SplatTypes.hpp"
#include "splat/render/SplatRenderer.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

namespace
{
	void require(bool condition, std::string const& message)
	{
		if (!condition)
		{
			throw std::runtime_error("[SplatRenderSelfTest] FAILED: " + message);
		}
	}

	FrameUniforms makeTestUniforms(glm::vec3 eye, glm::vec3 target, float width, float height)
	{
		glm::mat4 const view = glm::lookAt(eye, target, glm::vec3(0.0f, 0.0f, 1.0f));
		glm::mat4 const proj = glm::perspective(glm::radians(45.0f), width / height, 0.1f, 100.0f);

		return FrameUniforms
		{
			.view         = view,
			.proj         = proj,
			.viewProj     = proj * view,
			.cameraPos    = glm::vec4(eye, 1.0f),
			.viewport     = glm::vec4(width, height, proj[0][0] * width * 0.5f, proj[1][1] * height * 0.5f),
			.sunDirection = glm::vec4(glm::normalize(glm::vec3(0.3f, 0.4f, 1.0f)), 0.0f)
		};
	}

	std::vector<uint8_t> renderOffscreenAndReadback(
		VulkanContext const& context,
		SplatRenderer const& renderer,
		FrameUniformSets& uniformSets,
		FrameUniforms const& uniforms,
		uint32_t width,
		uint32_t height,
		float clearDepth)
	{
		vk::Extent2D const extent{ width, height };
		Image colorImg(
			context,
			extent,
			vk::Format::eB8G8R8A8Srgb,
			vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransferSrc,
			vk::ImageAspectFlagBits::eColor);
		Image depthImg(
			context,
			extent,
			vk::Format::eD32Sfloat,
			vk::ImageUsageFlagBits::eDepthStencilAttachment,
			vk::ImageAspectFlagBits::eDepth);

		vk::DescriptorSet const frameSet = uniformSets.write(0, uniforms);
		FeatureFrame const featureFrame
		{
			.commandBuffer = nullptr, // filled inside immediateSubmit
			.frameIndex    = 0,
			.extent        = extent,
			.frameSet      = frameSet,
			.uniforms      = uniforms
		};

		vk::DeviceSize const pixelBytes = static_cast<vk::DeviceSize>(width) * height * 4;
		vk::BufferCreateInfo stagingInfo
		{
			.size        = pixelBytes,
			.usage       = vk::BufferUsageFlagBits::eTransferDst,
			.sharingMode = vk::SharingMode::eExclusive
		};
		vk::raii::Buffer stagingBuf(context.getDevice(), stagingInfo);
		vk::MemoryRequirements const req = stagingBuf.getMemoryRequirements();
		vk::raii::DeviceMemory stagingMem(context.getDevice(), vk::MemoryAllocateInfo
		{
			.allocationSize  = req.size,
			.memoryTypeIndex = context.findMemoryType(req.memoryTypeBits, vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent)
		});
		stagingBuf.bindMemory(*stagingMem, 0);

		context.immediateSubmit([&](vk::raii::CommandBuffer const& cmd)
		{
			FeatureFrame const frame
			{
				.commandBuffer = cmd,
				.frameIndex    = featureFrame.frameIndex,
				.extent        = extent,
				.frameSet      = frameSet,
				.uniforms      = uniforms
			};

			renderer.recordCompute(frame);

			memoryBarrier(cmd, MemoryDependency
			{
				.srcStage  = vk::PipelineStageFlagBits2::eTransfer | vk::PipelineStageFlagBits2::eComputeShader,
				.srcAccess = vk::AccessFlagBits2::eTransferWrite | vk::AccessFlagBits2::eShaderStorageWrite,
				.dstStage  = vk::PipelineStageFlagBits2::eDrawIndirect | vk::PipelineStageFlagBits2::eVertexShader | vk::PipelineStageFlagBits2::eFragmentShader,
				.dstAccess = vk::AccessFlagBits2::eIndirectCommandRead | vk::AccessFlagBits2::eShaderStorageRead
			});

			transitionImage(cmd, *colorImg.getHandle(), colorImg.getAspectMask(),
			{
				.oldLayout = vk::ImageLayout::eUndefined,
				.newLayout = vk::ImageLayout::eColorAttachmentOptimal,
				.srcStage  = vk::PipelineStageFlagBits2::eTopOfPipe,
				.srcAccess = vk::AccessFlagBits2::eNone,
				.dstStage  = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				.dstAccess = vk::AccessFlagBits2::eColorAttachmentWrite
			});

			transitionImage(cmd, *depthImg.getHandle(), depthImg.getAspectMask(),
			{
				.oldLayout = vk::ImageLayout::eUndefined,
				.newLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal,
				.srcStage  = vk::PipelineStageFlagBits2::eTopOfPipe,
				.srcAccess = vk::AccessFlagBits2::eNone,
				.dstStage  = vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
				.dstAccess = vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite
			});

			vk::RenderingAttachmentInfo colorAttachment
			{
				.imageView   = *colorImg.getView(),
				.imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
				.loadOp      = vk::AttachmentLoadOp::eClear,
				.storeOp     = vk::AttachmentStoreOp::eStore,
				.clearValue  = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f)
			};

			vk::RenderingAttachmentInfo depthAttachment
			{
				.imageView   = *depthImg.getView(),
				.imageLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal,
				.loadOp      = vk::AttachmentLoadOp::eClear,
				.storeOp     = vk::AttachmentStoreOp::eDontCare,
				.clearValue  = vk::ClearDepthStencilValue(clearDepth, 0)
			};

			cmd.beginRendering(vk::RenderingInfo
			{
				.renderArea           = { .offset = { 0, 0 }, .extent = extent },
				.layerCount           = 1,
				.colorAttachmentCount = 1,
				.pColorAttachments    = &colorAttachment,
				.pDepthAttachment     = &depthAttachment
			});

			cmd.setViewport(0, vk::Viewport(0.0f, static_cast<float>(height), static_cast<float>(width), -static_cast<float>(height), 0.0f, 1.0f));
			cmd.setScissor(0, vk::Rect2D({ 0, 0 }, extent));

			renderer.recordBlended(frame);
			cmd.endRendering();

			transitionImage(cmd, *colorImg.getHandle(), colorImg.getAspectMask(),
			{
				.oldLayout = vk::ImageLayout::eColorAttachmentOptimal,
				.newLayout = vk::ImageLayout::eTransferSrcOptimal,
				.srcStage  = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
				.srcAccess = vk::AccessFlagBits2::eColorAttachmentWrite,
				.dstStage  = vk::PipelineStageFlagBits2::eTransfer,
				.dstAccess = vk::AccessFlagBits2::eTransferRead
			});

			cmd.copyImageToBuffer(
				*colorImg.getHandle(),
				vk::ImageLayout::eTransferSrcOptimal,
				*stagingBuf,
				vk::BufferImageCopy
				{
					.bufferOffset      = 0,
					.bufferRowLength   = 0,
					.bufferImageHeight = 0,
					.imageSubresource  = { vk::ImageAspectFlagBits::eColor, 0, 0, 1 },
					.imageOffset       = { 0, 0, 0 },
					.imageExtent       = { width, height, 1 }
				});
		});

		std::vector<uint8_t> pixels(pixelBytes);
		void* mapped = stagingMem.mapMemory(0, pixelBytes);
		std::memcpy(pixels.data(), mapped, pixelBytes);
		stagingMem.unmapMemory();
		return pixels;
	}
}

namespace splat
{
	void runRenderSelfTest(VulkanContext const& context)
	{
		std::cout << "[SplatRenderSelfTest] Running billboard render verification (the PLY loader is checked by SplatCheck)...\n";

		// Case 1: End-to-end GPU offscreen billboard render & alpha blending
		constexpr uint32_t kSize = 256;
		constexpr float kShC0 = 0.28209479177387814f;
		constexpr float kColorOne  =  0.5f / kShC0;
		constexpr float kColorZero = -0.5f / kShC0;

		Gaussian backBlue{};
		backBlue.center   = glm::vec3(0.0f, 8.0f, 2.0f);
		backBlue.rotation = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		backBlue.scale    = glm::vec3(0.45f);
		backBlue.opacity  = 0.95f;
		backBlue.f_dc     = glm::vec3(kColorZero, kColorZero, kColorOne);

		Gaussian frontRed{};
		frontRed.center   = glm::vec3(0.0f, 4.0f, 2.0f);
		frontRed.rotation = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		frontRed.scale    = glm::vec3(0.25f);
		frontRed.opacity  = 0.50f;
		frontRed.f_dc     = glm::vec3(kColorOne, kColorZero, kColorZero);

		std::array<Gaussian, 2> const twoSplats = { backBlue, frontRed };

		FrameUniformSets uniformSets(context, 1);
		FeatureSetup const setup
		{
			.formats        = { .color = vk::Format::eB8G8R8A8Srgb, .depth = vk::Format::eD32Sfloat },
			.framesInFlight = 1,
			.frameSetLayout = uniformSets.getLayout()
		};
		SplatRenderer renderer(context, setup, twoSplats);
		FrameUniforms const uniforms = makeTestUniforms({ 0.0f, 0.0f, 2.0f }, { 0.0f, 10.0f, 2.0f }, static_cast<float>(kSize), static_cast<float>(kSize));

		std::vector<uint8_t> const pixels = renderOffscreenAndReadback(context, renderer, uniformSets, uniforms, kSize, kSize, 1.0f);

		auto pixelAt = [&](uint32_t x, uint32_t y) -> std::array<uint8_t, 3>
		{
			size_t const idx = (static_cast<size_t>(y) * kSize + x) * 4;
			// BGRA8 -> RGB
			return { pixels[idx + 2], pixels[idx + 1], pixels[idx + 0] };
		};

		auto const centerRgb = pixelAt(kSize / 2, kSize / 2);
		auto const cornerRgb = pixelAt(0, 0);

		require(centerRgb[0] > 100 && centerRgb[2] > 50 && centerRgb[1] < 15,
			"Expected blended red+blue at center, got RGB(" +
			std::to_string(centerRgb[0]) + "," + std::to_string(centerRgb[1]) + "," + std::to_string(centerRgb[2]) + ")");
		require(cornerRgb[0] == 0 && cornerRgb[1] == 0 && cornerRgb[2] == 0,
			"Expected black background at corner (0,0), got RGB(" +
			std::to_string(cornerRgb[0]) + "," + std::to_string(cornerRgb[1]) + "," + std::to_string(cornerRgb[2]) + ")");

		std::cout << "  [PASS] Case 1: Offscreen billboard render & back-to-front blending verified (center RGB="
		          << static_cast<int>(centerRgb[0]) << "," << static_cast<int>(centerRgb[1]) << "," << static_cast<int>(centerRgb[2]) << ").\n";

		// Case 2: Depth occlusion & zero-splat safety
		std::vector<uint8_t> const occludedPixels = renderOffscreenAndReadback(context, renderer, uniformSets, uniforms, kSize, kSize, 0.01f);
		size_t const centerIdx = (static_cast<size_t>(kSize / 2) * kSize + (kSize / 2)) * 4;
		require(occludedPixels[centerIdx + 2] == 0 && occludedPixels[centerIdx + 1] == 0 && occludedPixels[centerIdx + 0] == 0,
			"Expected depth occlusion at clearDepth=0.01");

		SplatRenderer emptyRenderer(context, setup, {});
		(void)renderOffscreenAndReadback(context, emptyRenderer, uniformSets, uniforms, kSize, kSize, 1.0f);

		std::cout << "  [PASS] Case 2: Depth occlusion (DepthMode::TestOnly) & 0-splat safety verified.\n";
		std::cout << "[SplatRenderSelfTest] ALL CHECKS PASSED!\n";
	}
}
