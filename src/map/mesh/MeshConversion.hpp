#pragma once

// Conversions from the map meshes to plain indexed meshes.

#include "assets/MeshData.hpp"
#include "map/mesh/MapMeshData.hpp"
#include "map/mesh/TerrainMeshData.hpp"

// Same vertices and index order, so the TerrainChunk index ranges stay valid. Color is white.
MapMeshData terrainToMapMesh(TerrainMeshData const& terrain);

// To the renderer's MeshData (graphics/gpu/Mesh): keeps position, color and the albedo uv, drops the normals.
MeshData toMeshData(MapMeshData const& mesh);
