#pragma once

#include "splat/SplatTypes.hpp"

#include <filesystem>
#include <span>
#include <vector>

#include <glm/glm.hpp>

namespace splat
{
	enum class UpAxis
	{
		NegY, // COLMAP Y-down -> Z-up (default)
		PosY, // Y-up -> Z-up
		PosZ  // Z-up (identity)
	};

	struct PlyLoadOptions
	{
		UpAxis sourceUp = UpAxis::NegY;
		float  scale    = 1.0f;
	};

	struct SplatBounds
	{
		glm::vec3 min{ 0.0f };
		glm::vec3 max{ 0.0f };
		bool      valid = false;
	};

	struct LoadedSplatCloud
	{
		std::vector<Gaussian> gaussians;
		SplatBounds           bounds;
	};

	LoadedSplatCloud loadPly(std::filesystem::path const& path, PlyLoadOptions const& options = {});
	SplatBounds      computeBounds(std::span<Gaussian const> gaussians);
}
