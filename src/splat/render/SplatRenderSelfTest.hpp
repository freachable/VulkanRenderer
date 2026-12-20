#pragma once

#include "graphics/vulkan/VulkanContext.hpp"

namespace splat
{
	// Runs standalone verification of PlyLoader (binary parsing, activations, coordinate & SH rotation)
	// and SplatRenderer (offscreen billboard render, alpha blending, depth occlusion, 0-splat safety).
	// Throws std::runtime_error on any assertion failure.
	void runRenderSelfTest(VulkanContext const& context);
}
