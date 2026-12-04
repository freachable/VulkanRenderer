#pragma once

// p1_005 (GitHub #9), p1_008: conversions from P1's meshes to the formats around them.

#include "assets/MeshData.hpp"
#include "map/mesh/MapMesh.hpp"
#include "map/mesh/TerrainMesh.hpp"

// Same vertices and index order, so the TerrainChunk index ranges stay valid. Color is white.
MapMesh terrainToMapMesh(TerrainMesh const& terrain);

// To P4's MeshData (graphics/gpu/Mesh): keeps position, color and the albedo uv, drops the normals.
MeshData toMeshData(MapMesh const& mesh);
