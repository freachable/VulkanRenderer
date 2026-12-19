#pragma once

#include <glm/glm.hpp>

// Mirrors FrameUniforms in assets/shaders/common/frame.slang (set 0, binding 0).
struct FrameUniforms
{
	glm::mat4 view;
	glm::mat4 proj;
	glm::mat4 viewProj;
	glm::vec4 cameraPos;    // xyz world position
	glm::vec4 viewport;     // width, height, focal x, focal y in pixels
	glm::vec4 sunDirection; // xyz unit vector towards the sun
};

static_assert(sizeof(FrameUniforms) == 240);
