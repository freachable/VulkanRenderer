#include "splat/SplatScene.hpp"

#include "assets/AssetPaths.hpp"
#include "splat/SyntheticSplats.hpp"

#include <algorithm>
#include <limits>

namespace
{
	void scaleToSize(SplatScene& scene, float size)
	{
		glm::vec3 const extent  = scene.bounds.max - scene.bounds.min;
		float const     largest = std::max({ extent.x, extent.y, extent.z });
		if (size <= 0.0f || largest <= 0.0f)
		{
			return;
		}

		float const scale = size / largest;
		for (Gaussian& g : scene.gaussians)
		{
			g.center *= scale;
			g.scale  *= scale;
		}
		scene.bounds = computeSplatBounds(scene.gaussians);
	}
}

SplatScene loadSplatScene(SplatSceneConfig const& config)
{
	std::filesystem::path const path = config.file.value_or(AssetPaths::defaultGaussianPath());

	SplatScene scene;
	if (config.file || std::filesystem::exists(path))
	{
		scene.gaussians = loadPly(path, config.ply);
		scene.bounds    = computeSplatBounds(scene.gaussians);
		scene.source    = path.string();
	}
	else
	{
		scene.gaussians = generateRandomSplats();
		scene.bounds    = computeSplatBounds(scene.gaussians);
		scene.source    = "the synthetic cloud (no .ply at " + path.string() + ")";
		scaleToSize(scene, config.syntheticSize);
	}
	return scene;
}

SplatBounds computeSplatBounds(std::span<Gaussian const> gaussians)
{
	if (gaussians.empty())
	{
		return {};
	}

	glm::vec3 minPt(std::numeric_limits<float>::max());
	glm::vec3 maxPt(std::numeric_limits<float>::lowest());

	for (Gaussian const& g : gaussians)
	{
		minPt = glm::min(minPt, g.center);
		maxPt = glm::max(maxPt, g.center);
	}

	return SplatBounds
	{
		.min   = minPt,
		.max   = maxPt,
		.valid = true
	};
}

void placeOnGround(SplatScene& scene, glm::vec3 ground)
{
	if (!scene.bounds.valid)
	{
		return;
	}

	glm::vec3 const bottom(0.5f * (glm::vec2(scene.bounds.min) + glm::vec2(scene.bounds.max)), scene.bounds.min.z);
	glm::vec3 const offset = ground - bottom;

	for (Gaussian& g : scene.gaussians)
	{
		g.center += offset;
	}
	scene.bounds.min += offset;
	scene.bounds.max += offset;
}
