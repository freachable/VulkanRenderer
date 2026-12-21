#pragma once

// Entry point of the splat module. Include this one header to use splats:
//
//     #include "splat/SplatScene.hpp"
//
//     SplatScene scene = loadSplatScene({ .file = path, .syntheticSize = 300.0f });
//     placeOnGround(scene, { 0.0f, 0.0f, groundHeight });    // stand it on the terrain
//     SplatRenderer renderer(context, setup, scene.gaussians); // draws it (splat/render)
//
// The single steps are in io/PlyLoader and SyntheticSplats if only one is needed. The GPU part is in
// compute/ (projection and depth sort) and render/ (billboards). World space is Z-up, meters.

#include "splat/SplatTypes.hpp"
#include "splat/io/PlyLoader.hpp"

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>

// Of the gaussians' centers.
struct SplatBounds
{
	glm::vec3 min{ 0.0f };
	glm::vec3 max{ 0.0f };
	bool      valid = false;  // False for no gaussians.
};

struct SplatScene
{
	std::vector<Gaussian> gaussians;
	SplatBounds           bounds;
	std::string           source;  // The file, or a note that it is the synthetic cloud. For messages.
};

struct SplatSceneConfig
{
	// Default: AssetPaths::defaultGaussianPath() if it exists, else the synthetic cloud.
	std::optional<std::filesystem::path> file;
	PlyLoadOptions                       ply;

	// The synthetic cloud is scaled so that its largest side is this long. 0: as generated (about 80 m).
	float syntheticSize = 0.0f;
};

// Loads config.file, else the default file if there is one, else generateRandomSplats().
// Throws std::runtime_error if a .ply cannot be loaded.
SplatScene loadSplatScene(SplatSceneConfig const& config);

SplatBounds computeSplatBounds(std::span<Gaussian const> gaussians);

// Moves the scene so that the middle of its bounds' bottom is at `ground`. Nothing for an empty scene.
void placeOnGround(SplatScene& scene, glm::vec3 ground);
