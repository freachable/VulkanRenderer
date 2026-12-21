#pragma once

#include "splat/SplatTypes.hpp"

#include <cstdint>
#include <vector>

// A cone of random splats along +Y, 3 to 80 m from the origin, with random sizes, rotations,
// opacities (0.2 to 0.7) and SH colors. The same cloud for the same count (fixed seed).
// The app's cloud when there is no .ply, and the visible part of the GPU check's cloud.
std::vector<Gaussian> generateRandomSplats(uint32_t count = 10000);

// One gaussian with no SH bands above 0; rotation is normalized.
Gaussian makeGaussian(glm::vec3 center, glm::vec3 scale, glm::vec4 rotation, float opacity, glm::vec3 f_dc);
