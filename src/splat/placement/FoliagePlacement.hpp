#pragma once

#include "map/data/MapData.hpp"
#include "splat/SplatTypes.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace splat
{
	// A tree or bush as gaussians, Z-up, standing at the origin.
	struct FoliageTemplate
	{
		std::vector<Gaussian> gaussians;
	};

	struct FoliagePlacementOptions
	{
		uint32_t seed    = 1;
		float    density = 1.0f; // Scales the trees per square meter of every area type.
	};

	struct FoliagePlacement
	{
		std::vector<Gaussian> gaussians;  // All placed copies, in world space.
		uint32_t              treeCount = 0;
	};

	// Scatters copies of the templates over the map's foliage areas: how many and how big depends on
	// the area type (wood dense, park sparse, grass a few small ones), at least a crown apart, standing on
	// the terrain, each turned around Z and scaled a little. Templates with view-dependent color (SH
	// bands 1-3) are not turned, since their SH would have to be rotated too. Deterministic for a seed.
	FoliagePlacement placeFoliage(MapData const& map, std::span<FoliageTemplate const> templates,
	                              FoliagePlacementOptions const& options = {});
}
