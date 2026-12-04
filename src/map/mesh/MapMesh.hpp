#pragma once

// p1_008 (GitHub #12): plain indexed triangle mesh, the CPU path for drawing the map without a
// geometry shader. Made by BuildingExtrusion.hpp and MeshConversion.hpp.

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

struct MapMeshVertex
{
	glm::vec3 position;  // World space, Z-up.
	glm::vec3 normal;
	glm::vec3 color;     // Linear RGB; white for the terrain.
	glm::vec2 uv;        // Into the map's albedo texture.
};

struct MapMesh
{
	std::vector<MapMeshVertex> vertices;
	std::vector<uint32_t>      indices;   // Triangle list, counter-clockwise seen from outside.
};
