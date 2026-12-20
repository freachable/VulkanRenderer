#include "splat/render/SplatRenderSelfTest.hpp"

#include "graphics/gpu/Buffer.hpp"
#include "graphics/gpu/Image.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/renderer/FrameUniformSets.hpp"
#include "graphics/renderer/FrameUniforms.hpp"
#include "graphics/vulkan/Barriers.hpp"
#include "splat/SplatTypes.hpp"
#include "splat/io/PlyLoader.hpp"
#include "splat/render/SplatRenderer.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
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

	struct TempFileGuard
	{
		std::filesystem::path path;
		~TempFileGuard()
		{
			std::error_code ec;
			std::filesystem::remove(path, ec);
		}
	};

	glm::mat3 quatToMat3(glm::vec4 q)
	{
		q = glm::normalize(q);
		float const x = q.x;
		float const y = q.y;
		float const z = q.z;
		float const w = q.w;
		return glm::mat3(
			glm::vec3(1.0f - 2.0f * (y * y + z * z), 2.0f * (x * y + w * z),        2.0f * (x * z - w * y)),
			glm::vec3(2.0f * (x * y - w * z),        1.0f - 2.0f * (x * x + z * z), 2.0f * (y * z + w * x)),
			glm::vec3(2.0f * (x * z + w * y),        2.0f * (y * z - w * x),        1.0f - 2.0f * (x * x + y * y)));
	}

	glm::vec3 evalSHCpu(Gaussian const& g, glm::vec3 const& dir)
	{
		constexpr float SH_C0   = 0.28209479177387814f;
		constexpr float SH_C1   = 0.4886025119029199f;
		constexpr float SH_C2_0 = 1.0925484305920792f;
		constexpr float SH_C2_1 = -1.0925484305920792f;
		constexpr float SH_C2_2 = 0.31539156525252005f;
		constexpr float SH_C2_3 = -1.0925484305920792f;
		constexpr float SH_C2_4 = 0.5462742152960396f;
		constexpr float SH_C3_0 = -0.5900435899266435f;
		constexpr float SH_C3_1 = 2.890611442640554f;
		constexpr float SH_C3_2 = -0.4570457994644658f;
		constexpr float SH_C3_3 = 0.3731763325901154f;
		constexpr float SH_C3_4 = -0.4570457994644658f;
		constexpr float SH_C3_5 = 1.445305721320277f;
		constexpr float SH_C3_6 = -0.5900435899266435f;

		auto coeff = [&](size_t idx) -> glm::vec3
		{
			return glm::vec3(g.f_rest[idx * 3 + 0], g.f_rest[idx * 3 + 1], g.f_rest[idx * 3 + 2]);
		};

		float const x = dir.x;
		float const y = dir.y;
		float const z = dir.z;
		float const xx = x * x;
		float const yy = y * y;
		float const zz = z * z;
		float const xy = x * y;
		float const yz = y * z;
		float const xz = x * z;

		glm::vec3 res = SH_C0 * g.f_dc;
		res += -SH_C1 * y * coeff(0) + SH_C1 * z * coeff(1) - SH_C1 * x * coeff(2);
		res += SH_C2_0 * xy * coeff(3)
			+ SH_C2_1 * yz * coeff(4)
			+ SH_C2_2 * (2.0f * zz - xx - yy) * coeff(5)
			+ SH_C2_3 * xz * coeff(6)
			+ SH_C2_4 * (xx - yy) * coeff(7);
		res += SH_C3_0 * y * (3.0f * xx - yy) * coeff(8)
			+ SH_C3_1 * xy * z * coeff(9)
			+ SH_C3_2 * y * (4.0f * zz - xx - yy) * coeff(10)
			+ SH_C3_3 * z * (2.0f * zz - 3.0f * xx - 3.0f * yy) * coeff(11)
			+ SH_C3_4 * x * (4.0f * zz - xx - yy) * coeff(12)
			+ SH_C3_5 * z * (xx - yy) * coeff(13)
			+ SH_C3_6 * x * (xx - 3.0f * yy) * coeff(14);
		return res + 0.5f;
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

	void testPlyLoader()
	{
		std::filesystem::path const tmpDir = std::filesystem::temp_directory_path();
		TempFileGuard guardA{ tmpDir / "vr_test_splat_a.ply" };
		TempFileGuard guardB{ tmpDir / "vr_test_splat_b.ply" };

		// File A: Inria layout with extra `nx` property, logit opacity, log scale, (w,x,y,z) rot, 45 planar f_rest
		{
			std::ofstream out(guardA.path, std::ios::binary);
			out << "ply\nformat binary_little_endian 1.0\nelement vertex 1\n"
				<< "property float x\nproperty float y\nproperty float z\n"
				<< "property float nx\n"
				<< "property float f_dc_0\nproperty float f_dc_1\nproperty float f_dc_2\n";
			for (int i = 0; i < 45; ++i)
			{
				out << "property float f_rest_" << i << "\n";
			}
			out << "property float opacity\n"
				<< "property float scale_0\nproperty float scale_1\nproperty float scale_2\n"
				<< "property float rot_0\nproperty float rot_1\nproperty float rot_2\nproperty float rot_3\n"
				<< "end_header\n";

			std::vector<float> v;
			v.push_back(1.0f);  // x
			v.push_back(-2.0f); // y
			v.push_back(3.0f);  // z
			v.push_back(99.0f); // nx (ignored)
			v.push_back(0.2f); v.push_back(-0.1f); v.push_back(0.4f); // f_dc
			for (int c = 0; c < 3; ++c)
			{
				for (int k = 0; k < 15; ++k)
				{
					v.push_back(0.03f * static_cast<float>((k + 1) * (c + 1)) * ((k % 2 == 0) ? 1.0f : -1.0f));
				}
			}
			v.push_back(0.0f); // logit opacity -> 0.5
			v.push_back(0.0f); v.push_back(std::log(2.0f)); v.push_back(std::log(0.5f)); // log scales
			// rot_(w,x,y,z) = (0.5, 0.5, 0.5, 0.5)
			v.push_back(0.5f); v.push_back(0.5f); v.push_back(0.5f); v.push_back(0.5f);

			out.write(reinterpret_cast<char const*>(v.data()), static_cast<std::streamsize>(v.size() * sizeof(float)));
		}

		auto const cloudPosZ = splat::loadPly(guardA.path, { .sourceUp = splat::UpAxis::PosZ, .scale = 1.0f });
		auto const cloudNegY = splat::loadPly(guardA.path, { .sourceUp = splat::UpAxis::NegY, .scale = 2.0f });
		auto const cloudPosY = splat::loadPly(guardA.path, { .sourceUp = splat::UpAxis::PosY, .scale = 1.0f });

		require(cloudNegY.gaussians.size() == 1, "Expected 1 gaussian from File A");
		Gaussian const& gZ    = cloudPosZ.gaussians[0];
		Gaussian const& gNegY = cloudNegY.gaussians[0];
		Gaussian const& gPosY = cloudPosY.gaussians[0];

		require(glm::length(gNegY.center - glm::vec3(2.0f, 6.0f, 4.0f)) < 1e-5f, "NegY center/scale mismatch");
		require(glm::length(gNegY.scale - glm::vec3(2.0f, 4.0f, 1.0f)) < 1e-5f, "NegY exp scale mismatch");
		require(std::abs(gNegY.opacity - 0.5f) < 1e-5f, "Logit opacity sigmoid mismatch");

		// Verify rotation equivalence: R(q_world) == R_x(-90) * R(q_orig)
		glm::mat3 const rxNeg90(
			glm::vec3(1.0f,  0.0f, 0.0f),
			glm::vec3(0.0f,  0.0f, -1.0f),
			glm::vec3(0.0f,  1.0f, 0.0f));
		glm::mat3 const expectedR = rxNeg90 * quatToMat3(gZ.rotation);
		glm::mat3 const actualR   = quatToMat3(gNegY.rotation);
		for (int col = 0; col < 3; ++col)
		{
			require(glm::length(expectedR[col] - actualR[col]) < 1e-5f, "NegY quaternion rotation mismatch");
		}

		// Verify SH directional invariance under NegY and PosY rotations
		std::array<glm::vec3, 4> const testDirs = {
			glm::normalize(glm::vec3(0.3f, -0.7f, 0.6f)),
			glm::normalize(glm::vec3(-0.8f, 0.2f, -0.5f)),
			glm::normalize(glm::vec3(0.1f, 0.9f, -0.4f)),
			glm::normalize(glm::vec3(-0.4f, -0.4f, 0.8f))
		};
		for (glm::vec3 const& d : testDirs)
		{
			glm::vec3 const refColor = evalSHCpu(gZ, d);
			glm::vec3 const dNegY(d.x, d.z, -d.y);
			glm::vec3 const dPosY(d.x, -d.z, d.y);
			require(glm::length(evalSHCpu(gNegY, dNegY) - refColor) < 1e-4f, "NegY SH rotation invariance failed");
			require(glm::length(evalSHCpu(gPosY, dPosY) - refColor) < 1e-4f, "PosY SH rotation invariance failed");
		}

		// File B: opacity_linear + degree 0 (no f_rest) + reordered properties
		{
			std::ofstream out(guardB.path, std::ios::binary);
			out << "ply\nformat binary_little_endian 1.0\nelement vertex 1\n"
				<< "property float opacity_linear\n"
				<< "property float z\nproperty float y\nproperty float x\n"
				<< "property float scale_0\nproperty float scale_1\nproperty float scale_2\n"
				<< "property float rot_0\nproperty float rot_1\nproperty float rot_2\nproperty float rot_3\n"
				<< "property float f_dc_0\nproperty float f_dc_1\nproperty float f_dc_2\n"
				<< "end_header\n";
			std::array<float, 14> v = { 0.77f, 0.0f, 0.0f, 0.0f, -1.0f, -1.0f, -1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.1f, 0.2f, 0.3f };
			out.write(reinterpret_cast<char const*>(v.data()), sizeof(v));
		}
		auto const cloudB = splat::loadPly(guardB.path, { .sourceUp = splat::UpAxis::PosZ, .scale = 1.0f });
		require(cloudB.gaussians.size() == 1, "Expected 1 gaussian from File B");
		require(std::abs(cloudB.gaussians[0].opacity - 0.77f) < 1e-5f, "opacity_linear mismatch");
		for (float c : cloudB.gaussians[0].f_rest)
		{
			require(c == 0.0f, "Expected zeroed f_rest for degree-0 PLY");
		}

		std::cout << "  [PASS] Case 1: PlyLoader binary parsing, activations, quaternion & SH rotation verified.\n";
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
		std::cout << "[SplatRenderSelfTest] Running P3 PLY loader & billboard render verification...\n";

		// Case 1: PlyLoader
		testPlyLoader();

		// Case 2: End-to-end GPU offscreen billboard render & alpha blending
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

		std::cout << "  [PASS] Case 2: Offscreen billboard render & back-to-front blending verified (center RGB="
		          << static_cast<int>(centerRgb[0]) << "," << static_cast<int>(centerRgb[1]) << "," << static_cast<int>(centerRgb[2]) << ").\n";

		// Case 3: Depth occlusion & zero-splat safety
		std::vector<uint8_t> const occludedPixels = renderOffscreenAndReadback(context, renderer, uniformSets, uniforms, kSize, kSize, 0.01f);
		size_t const centerIdx = (static_cast<size_t>(kSize / 2) * kSize + (kSize / 2)) * 4;
		require(occludedPixels[centerIdx + 2] == 0 && occludedPixels[centerIdx + 1] == 0 && occludedPixels[centerIdx + 0] == 0,
			"Expected depth occlusion at clearDepth=0.01");

		SplatRenderer emptyRenderer(context, setup, {});
		(void)renderOffscreenAndReadback(context, emptyRenderer, uniformSets, uniforms, kSize, kSize, 1.0f);

		std::cout << "  [PASS] Case 3: Depth occlusion (DepthMode::TestOnly) & 0-splat safety verified.\n";
		std::cout << "[SplatRenderSelfTest] ALL CHECKS PASSED!\n";
	}
}
