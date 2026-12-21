#pragma once

// Conversion from the terrain mesh to a plain indexed mesh, for the OBJ export and MapCheck.

#include "map/mesh/MapMeshData.hpp"
#include "map/mesh/TerrainMeshData.hpp"

// Same vertices and index order, so the TerrainChunk index ranges stay valid. Color is white.
MapMeshData terrainToMapMesh(TerrainMeshData const& terrain);
