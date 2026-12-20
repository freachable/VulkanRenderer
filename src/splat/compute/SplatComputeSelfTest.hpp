#pragma once

#include "graphics/vulkan/VulkanContext.hpp"
#include "splat/SplatTypes.hpp"

#include <cstdint>
#include <vector>

namespace splat
{
	// Generates a deterministic synthetic Z-up Gaussian cloud containing:
	// - visible randomized splats (with SH bands 0..3)
	// - an elongated anisotropic splat and an isotropic circular splat
	// - culled splats (zero/low opacity, behind camera, off-frustum, beyond far plane)
	struct SyntheticCloud
	{
		std::vector<Gaussian> gaussians;
		uint32_t              expectedVisibleCount = 0;
	};

	SyntheticCloud generateSyntheticCloud(uint32_t randomVisibleCount = 10000);

	// Only the randomized visible splats of the synthetic cloud: a cone along +Y, 3 to 80 m from the
	// origin, with random sizes, rotations, opacities and SH colors. Also the app's default cloud.
	std::vector<Gaussian> generateRandomSplats(uint32_t count = 10000);

	// Runs standalone GPU verification of SplatComputePipeline (upload -> project.slang -> vk_radix_sort -> CPU readback).
	// Throws std::runtime_error on any assertion failure.
	void runComputeSelfTest(VulkanContext const& context);
}
