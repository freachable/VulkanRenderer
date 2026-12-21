#pragma once

#include "graphics/renderer/FrameUniforms.hpp"

#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>

// Input 3D Gaussian (256 bytes, std430).
// Filled on the CPU by loadPly() or generateRandomSplats() with pre-activated opacity/scale and unit quaternion rotation.
// Uploaded to the GPU by SplatComputePipeline::upload() into Set 1, Binding 0.
struct Gaussian
{
	glm::vec3 center;     // 12 B  (world pos, Z-up)
	float     pad0;       // 4 B   (aligns rotation to 16 B)
	glm::vec4 rotation;   // 16 B  (unit quaternion: x, y, z, w)
	glm::vec3 scale;      // 12 B  (pre-activated exp scale)
	float     opacity;    // 4 B   (pre-activated sigmoid opacity [0, 1])
	glm::vec3 f_dc;       // 12 B  (SH band 0)
	float     pad1;       // 4 B   (aligns f_rest to 16 B)
	float     f_rest[45]; // 180 B (SH bands 1-3: 15 coeffs * 3 channels, interleaved RGB)
	float     pad2[3];    // 12 B  (pads struct 244 B -> 256 B for std430 16-byte array stride)
};

// Output 2D projected Gaussian (64 bytes, std430).
// Written by project.slang, read by the billboard vertex/fragment shaders (render.slang).
struct ProjectedSplat2D
{
	alignas(16) glm::vec4 ndcCenterDepth; // xy = NDC center [-1, 1], z = NDC depth [0, 1], w = positive view-space depth
	alignas(16) glm::vec4 axes;           // xy = 3-sigma major axis (NDC), zw = 3-sigma minor axis (NDC)
	alignas(16) glm::vec4 conicOpacity;   // xyz = inverse 2D covariance (a, b, c), w = opacity
	alignas(16) glm::vec4 color;          // rgb = SH-evaluated RGB color, w = unused
};

// Matches VkDrawIndirectCommand (16 bytes).
// project.slang atomically increments instanceCount for each surviving splat.
struct DrawIndirectCommand
{
	uint32_t vertexCount   = 6; // 2 triangles per billboard quad
	uint32_t instanceCount = 0;
	uint32_t firstVertex   = 0;
	uint32_t firstInstance = 0;
};

// Push constants for the projection dispatch (project.slang).
struct SplatComputePushConstants
{
	uint32_t numGaussians = 0;
};

// Compile-time layout checks to guarantee C++ <-> Slang std430 compatibility.
static_assert(sizeof(Gaussian) == 256);
static_assert(offsetof(Gaussian, center) == 0);
static_assert(offsetof(Gaussian, rotation) == 16);
static_assert(offsetof(Gaussian, scale) == 32);
static_assert(offsetof(Gaussian, opacity) == 44);
static_assert(offsetof(Gaussian, f_dc) == 48);
static_assert(offsetof(Gaussian, f_rest) == 64);
static_assert(offsetof(Gaussian, pad2) == 244);

static_assert(sizeof(ProjectedSplat2D) == 64);
static_assert(offsetof(ProjectedSplat2D, ndcCenterDepth) == 0);
static_assert(offsetof(ProjectedSplat2D, axes) == 16);
static_assert(offsetof(ProjectedSplat2D, conicOpacity) == 32);
static_assert(offsetof(ProjectedSplat2D, color) == 48);

static_assert(sizeof(DrawIndirectCommand) == 16);
static_assert(offsetof(DrawIndirectCommand, instanceCount) == 4);
