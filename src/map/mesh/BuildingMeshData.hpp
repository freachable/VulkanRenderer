#pragma once

#include "map/data/MapData.hpp"
#include "map/mesh/DrawRange.hpp"

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// Input of the building geometry shader: the footprint triangles, flat on the ground. The geometry
// shader emits each triangle at roof height plus a wall quad for every edge on the outline.
// Triangles are not indexed, since the wall flag belongs to a triangle's edge, not to a shared vertex.
// Holds no GPU resources; map/render/MapVertexLayout describes how it is fed to the shader.
struct BuildingVertex
{
	glm::vec2 footprint;   // (x, y)
	float     baseHeight;  // World z of the wall bottoms (slightly below the terrain).
	float     roofHeight;  // World z of the roof.
	glm::vec3 color;       // Linear RGB
	float     wallMask;    // 1 if the edge from this vertex to the next one of its triangle is on the outline.
};

// One building's vertex range and its extruded bounding box, for culling.
struct BuildingDraw
{
	DrawRange vertices;  // Its triangles in BuildingMeshData::vertices.
	glm::vec3 boundsMin{ 0.0f };
	glm::vec3 boundsMax{ 0.0f };
};

struct BuildingMeshData
{
	std::vector<BuildingVertex> vertices;
	std::vector<BuildingDraw>   buildings;
};

// Places every building on the terrain and builds the geometry shader input.
// Buildings with fewer than 3 points, no valid triangles or a non-positive height are skipped.
BuildingMeshData buildBuildingMesh(MapData const& map);
