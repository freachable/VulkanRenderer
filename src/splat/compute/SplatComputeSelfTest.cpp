#include "splat/compute/SplatComputeSelfTest.hpp"

#include "graphics/renderer/FrameUniformSets.hpp"
#include "graphics/renderer/FrameUniforms.hpp"
#include "splat/compute/ComputeUtils.hpp"
#include "splat/compute/SplatComputePipeline.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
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
			throw std::runtime_error("[SplatComputeSelfTest] FAILED: " + message);
		}
	}

	bool isFiniteVec4(glm::vec4 const& v)
	{
		return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w);
	}

	FrameUniforms makeTestUniforms(glm::vec3 eye, glm::vec3 target, float width = 1280.0f, float height = 720.0f)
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

	Gaussian makeBaseGaussian(glm::vec3 center, glm::vec3 scale, glm::vec4 rotation, float opacity, glm::vec3 f_dc)
	{
		Gaussian g{};
		g.center   = center;
		g.rotation = glm::normalize(rotation);
		g.scale    = scale;
		g.opacity  = opacity;
		g.f_dc     = f_dc;
		return g;
	}
}

namespace splat
{
	std::vector<Gaussian> generateRandomSplats(uint32_t count)
	{
		std::vector<Gaussian> gaussians;
		gaussians.reserve(count);

		std::mt19937 rng(42);
		std::uniform_real_distribution<float> distDepth(3.0f, 80.0f);
		std::uniform_real_distribution<float> distSpread(-0.35f, 0.35f);
		std::uniform_real_distribution<float> distScale(0.05f, 0.45f);
		std::uniform_real_distribution<float> distQuat(-1.0f, 1.0f);
		std::uniform_real_distribution<float> distOpacity(0.2f, 0.7f); // Keep 0.777f strictly unique for the tagged anisotropic splat
		std::uniform_real_distribution<float> distSh(-0.5f, 0.5f);

		for (uint32_t i = 0; i < count; ++i)
		{
			float const d = distDepth(rng);
			glm::vec3 const pos(distSpread(rng) * d * 0.5f, d, 2.0f + distSpread(rng) * d * 0.4f);
			glm::vec3 const scale(distScale(rng), distScale(rng), distScale(rng));

			glm::vec4 q(distQuat(rng), distQuat(rng), distQuat(rng), distQuat(rng));
			if (glm::dot(q, q) < 1e-6f)
			{
				q = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
			}

			Gaussian g = makeBaseGaussian(pos, scale, q, distOpacity(rng), { distSh(rng), distSh(rng), distSh(rng) });
			for (size_t k = 0; k < 45; ++k)
			{
				g.f_rest[k] = distSh(rng) * 0.2f;
			}
			gaussians.push_back(g);
		}
		return gaussians;
	}

	SyntheticCloud generateSyntheticCloud(uint32_t randomVisibleCount)
	{
		constexpr uint32_t kCulledPerCategory = 100;

		SyntheticCloud cloud;
		cloud.gaussians.reserve(randomVisibleCount + 2 + 4 * kCulledPerCategory);

		// 1. Culled: zero & sub-threshold opacity right in front of the camera
		for (uint32_t i = 0; i < kCulledPerCategory; ++i)
		{
			float const alpha = (i % 2 == 0) ? 0.0f : (0.5f / 255.0f);
			cloud.gaussians.push_back(makeBaseGaussian({ 0.0f, 10.0f, 2.0f }, { 0.2f, 0.2f, 0.2f }, { 0, 0, 0, 1 }, alpha, { 0, 0, 0 }));
		}

		// 2. Culled: behind the camera (camera is at (0, 0, 2) looking toward +Y)
		for (uint32_t i = 0; i < kCulledPerCategory; ++i)
		{
			cloud.gaussians.push_back(makeBaseGaussian({ 0.0f, -5.0f - 0.1f * static_cast<float>(i), 2.0f }, { 0.2f, 0.2f, 0.2f }, { 0, 0, 0, 1 }, 0.9f, { 0, 0, 0 }));
		}

		// 3. Culled: far outside horizontal screen frustum (|ndc.x| >> 1.3)
		for (uint32_t i = 0; i < kCulledPerCategory; ++i)
		{
			cloud.gaussians.push_back(makeBaseGaussian({ 500.0f, 10.0f, 2.0f }, { 0.2f, 0.2f, 0.2f }, { 0, 0, 0, 1 }, 0.9f, { 0, 0, 0 }));
		}

		// 4. Culled: beyond far plane (far = 100.0)
		for (uint32_t i = 0; i < kCulledPerCategory; ++i)
		{
			cloud.gaussians.push_back(makeBaseGaussian({ 0.0f, 150.0f + static_cast<float>(i), 2.0f }, { 0.2f, 0.2f, 0.2f }, { 0, 0, 0, 1 }, 0.9f, { 0, 0, 0 }));
		}

		// 5. Visible: elongated anisotropic splat with non-zero SH bands 1..3
		// Tagged with a distinct opacity (0.777f) so the validator can inspect it specifically.
		{
			// 30 deg rotation around Y (view axis) tilts the elongated X axis in screen space.
			float const halfAngle = glm::radians(15.0f);
			glm::vec4 const rot(0.0f, std::sin(halfAngle), 0.0f, std::cos(halfAngle));
			Gaussian g = makeBaseGaussian({ 0.0f, 12.0f, 2.0f }, { 2.5f, 0.08f, 0.08f }, rot, 0.777f, { 0.1f, 0.2f, 0.3f });
			for (size_t k = 0; k < 45; ++k)
			{
				g.f_rest[k] = (k % 3 == 0) ? 0.35f : -0.15f;
			}
			cloud.gaussians.push_back(g);
		}

		// 6. Visible: strictly circular isotropic splat (tests NaN-safe b == 0, a == c eigenvector branch)
		cloud.gaussians.push_back(makeBaseGaussian({ 0.0f, 15.0f, 2.0f }, { 0.25f, 0.25f, 0.25f }, { 0, 0, 0, 1 }, 0.85f, { 0.0f, 0.0f, 0.0f }));

		// 7. Visible: randomized splats well inside the frustum
		std::vector<Gaussian> const random = generateRandomSplats(randomVisibleCount);
		cloud.gaussians.insert(cloud.gaussians.end(), random.begin(), random.end());

		cloud.expectedVisibleCount = randomVisibleCount + 2;
		return cloud;
	}

	void runComputeSelfTest(VulkanContext const& context)
	{
		auto const props = context.getPhysicalDevice().getProperties2<
			vk::PhysicalDeviceProperties2,
			vk::PhysicalDeviceSubgroupProperties>();
		auto const& devProps = props.get<vk::PhysicalDeviceProperties2>().properties;
		auto const& subProps = props.get<vk::PhysicalDeviceSubgroupProperties>();
		std::cout << "[SplatComputeSelfTest] GPU: " << devProps.deviceName.data()
		          << " (subgroupSize=" << subProps.subgroupSize
		          << ", maxSharedMem=" << devProps.limits.maxComputeSharedMemorySize << ")\n";
		std::cout << "[SplatComputeSelfTest] Running standalone GPU compute verification...\n";

		FrameUniformSets uniformSets(context, 1);
		SyntheticCloud const cloud = generateSyntheticCloud(10000);
		uint32_t const capacity = static_cast<uint32_t>(cloud.gaussians.size());

		SplatComputePipeline pipeline(context, uniformSets.getLayout(), capacity);

		// -------------------------------------------------------------------------
		// Case 1: Mixed visible + culled synthetic cloud (10,402 total -> 10,002 visible)
		// -------------------------------------------------------------------------
		pipeline.upload(context, cloud.gaussians);

		FrameUniforms const uniforms1 = makeTestUniforms({ 0.0f, 0.0f, 2.0f }, { 0.0f, 20.0f, 2.0f });
		vk::DescriptorSet const frameSet = uniformSets.write(0, uniforms1);

		context.immediateSubmit([&](vk::raii::CommandBuffer const& cmd)
		{
			pipeline.recordCompute(cmd, frameSet, pipeline.getUploadedCount());
		});

		auto const cmdReadback = readbackBuffer<DrawIndirectCommand>(context, pipeline.getIndirectBuffer(), 1);
		DrawIndirectCommand const& indirect = cmdReadback[0];

		require(indirect.vertexCount == 6, "vertexCount != 6 (got " + std::to_string(indirect.vertexCount) + ")");
		require(indirect.firstVertex == 0, "firstVertex != 0");
		require(indirect.firstInstance == 0, "firstInstance != 0");
		require(indirect.instanceCount == cloud.expectedVisibleCount,
			"instanceCount mismatch: expected " + std::to_string(cloud.expectedVisibleCount) +
			", got " + std::to_string(indirect.instanceCount));

		auto const projected = readbackBuffer<ProjectedSplat2D>(context, pipeline.getProjectedBuffer(), indirect.instanceCount);
		auto const sortedIdx = readbackBuffer<uint32_t>(context, pipeline.getSortedIndicesBuffer(), indirect.instanceCount);

		bool foundAnisotropic = false;
		for (uint32_t i = 0; i < indirect.instanceCount; ++i)
		{
			ProjectedSplat2D const& s = projected[i];
			require(isFiniteVec4(s.ndcCenterDepth), "Non-finite ndcCenterDepth at slot " + std::to_string(i));
			require(isFiniteVec4(s.axes), "Non-finite axes at slot " + std::to_string(i));
			require(isFiniteVec4(s.conicOpacity), "Non-finite conicOpacity at slot " + std::to_string(i));
			require(isFiniteVec4(s.color), "Non-finite color at slot " + std::to_string(i));
			require(s.conicOpacity.x > 0.0f && s.conicOpacity.z > 0.0f, "Non-positive-definite conic at slot " + std::to_string(i));
			require(s.color.r >= 0.0f && s.color.g >= 0.0f && s.color.b >= 0.0f, "Negative RGB color at slot " + std::to_string(i));

			if (std::abs(s.conicOpacity.w - 0.777f) < 1e-4f)
			{
				foundAnisotropic = true;
				float const majorLen = glm::length(glm::vec2(s.axes.x, s.axes.y));
				float const minorLen = glm::length(glm::vec2(s.axes.z, s.axes.w));
				std::cout << "  [INFO] Anisotropic splat NDC axes: major=" << majorLen
				          << " minor=" << minorLen << " ratio=" << (majorLen / minorLen) << "\n";
				require(minorLen > 0.0f && (majorLen / minorLen) > 5.0f,
					"Anisotropic splat major/minor ratio too small: " + std::to_string(majorLen / minorLen));
			}
		}
		require(foundAnisotropic, "Tagged anisotropic splat (opacity=0.777) missing from projected output");

		// Verify sortedIndices is a 1-to-1 permutation of [0 .. instanceCount - 1]
		// and strictly back-to-front (descending depth) on both ndcCenterDepth.z and ndcCenterDepth.w.
		std::vector<uint8_t> seen(indirect.instanceCount, 0);
		for (uint32_t i = 0; i < indirect.instanceCount; ++i)
		{
			uint32_t const idx = sortedIdx[i];
			require(idx < indirect.instanceCount, "Sorted index out of bounds: " + std::to_string(idx));
			require(seen[idx] == 0, "Duplicate sorted index: " + std::to_string(idx));
			seen[idx] = 1;

			if (i > 0)
			{
				ProjectedSplat2D const& prev = projected[sortedIdx[i - 1]];
				ProjectedSplat2D const& curr = projected[idx];
				require(prev.ndcCenterDepth.w >= curr.ndcCenterDepth.w,
					"View depth not descending back-to-front at sorted pos " + std::to_string(i));
				// NDC depth (clip.z / clip.w) is monotonic with view depth up to 1-2 ULPs of float32
				// division rounding near the far plane (z ~ 1.0).
				require(prev.ndcCenterDepth.z + 1e-6f >= curr.ndcCenterDepth.z,
					"NDC depth not descending back-to-front at sorted pos " + std::to_string(i) +
					" (prev.z=" + std::to_string(prev.ndcCenterDepth.z) +
					", curr.z=" + std::to_string(curr.ndcCenterDepth.z) +
					", prev.w=" + std::to_string(prev.ndcCenterDepth.w) +
					", curr.w=" + std::to_string(curr.ndcCenterDepth.w) + ")");
			}
		}

		std::cout << "  [PASS] Case 1: " << capacity << " uploaded -> " << indirect.instanceCount
		          << " visible, 0 NaN/Inf, anisotropic quad OK, back-to-front sort verified.\n";

		// -------------------------------------------------------------------------
		// Case 2: All-culled edge case (camera looks completely away -> instanceCount == 0)
		// -------------------------------------------------------------------------
		FrameUniforms const uniformsAway = makeTestUniforms({ 0.0f, 0.0f, 2.0f }, { 0.0f, -20.0f, 2.0f });
		// Re-upload only positive-Y splats so looking toward -Y culls 100% of them
		std::vector<Gaussian> frontOnly(64, makeBaseGaussian({ 0.0f, 15.0f, 2.0f }, { 0.2f, 0.2f, 0.2f }, { 0, 0, 0, 1 }, 0.9f, { 0, 0, 0 }));
		pipeline.upload(context, frontOnly);
		vk::DescriptorSet const frameSetAway = uniformSets.write(0, uniformsAway);

		context.immediateSubmit([&](vk::raii::CommandBuffer const& cmd)
		{
			pipeline.recordCompute(cmd, frameSetAway, pipeline.getUploadedCount());
		});

		auto const awayReadback = readbackBuffer<DrawIndirectCommand>(context, pipeline.getIndirectBuffer(), 1);
		require(awayReadback[0].vertexCount == 6, "All-culled case: vertexCount != 6");
		require(awayReadback[0].instanceCount == 0, "All-culled case: expected instanceCount == 0, got " + std::to_string(awayReadback[0].instanceCount));
		std::cout << "  [PASS] Case 2: All-culled edge case (instanceCount == 0, no stale accumulation).\n";

		// -------------------------------------------------------------------------
		// Case 3: SH Degree 1-3 view-dependence check (opposite viewing directions)
		// -------------------------------------------------------------------------
		Gaussian shSplat = makeBaseGaussian({ 0.0f, 10.0f, 2.0f }, { 0.3f, 0.3f, 0.3f }, { 0, 0, 0, 1 }, 0.95f, { 0.0f, 0.0f, 0.0f });
		// Strong degree-1 Y coefficient (index 0: -SH_C1 * y * coeff) so +Y vs -Y views produce distinct RGB
		shSplat.f_rest[0] =  0.8f; // R
		shSplat.f_rest[1] = -0.6f; // G
		shSplat.f_rest[2] =  0.4f; // B
		std::vector<Gaussian> singleSplat = { shSplat };
		pipeline.upload(context, singleSplat);

		// View A: camera at (0, 0, 2) looking +Y toward (0, 10, 2) -> dir = (0, +1, 0)
		vk::DescriptorSet const setA = uniformSets.write(0, makeTestUniforms({ 0.0f, 0.0f, 2.0f }, { 0.0f, 10.0f, 2.0f }));
		context.immediateSubmit([&](vk::raii::CommandBuffer const& cmd)
		{
			pipeline.recordCompute(cmd, setA, 1);
		});
		glm::vec3 const colorA = glm::vec3(readbackBuffer<ProjectedSplat2D>(context, pipeline.getProjectedBuffer(), 1)[0].color);

		// View B: camera at (0, 20, 2) looking -Y toward (0, 10, 2) -> dir = (0, -1, 0)
		vk::DescriptorSet const setB = uniformSets.write(0, makeTestUniforms({ 0.0f, 20.0f, 2.0f }, { 0.0f, 10.0f, 2.0f }));
		context.immediateSubmit([&](vk::raii::CommandBuffer const& cmd)
		{
			pipeline.recordCompute(cmd, setB, 1);
		});
		glm::vec3 const colorB = glm::vec3(readbackBuffer<ProjectedSplat2D>(context, pipeline.getProjectedBuffer(), 1)[0].color);

		float const colorDiff = glm::length(colorA - colorB);
		require(colorDiff > 0.3f, "SH degree 1-3 did not produce view-dependent color change (diff=" + std::to_string(colorDiff) + ")");
		std::cout << "  [PASS] Case 3: SH view-dependence verified (colorA=(" << colorA.r << "," << colorA.g << "," << colorA.b
		          << "), colorB=(" << colorB.r << "," << colorB.g << "," << colorB.b << ")).\n";

		std::cout << "[SplatComputeSelfTest] ALL CHECKS PASSED!\n";
	}
}
