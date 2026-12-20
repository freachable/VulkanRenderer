#pragma once

// CPU extrusion of the buildings, by the same rules as the geometry shader
// (assets/shaders/map/building.slang): a roof per footprint triangle plus one wall per outline edge.
// The renderer extrudes on the GPU; this path is for the OBJ export and MapCheck.

#include "map/data/MapData.hpp"
#include "map/mesh/BuildingMeshData.hpp"
#include "map/mesh/MapMeshData.hpp"

MapMeshData extrudeBuildings(MapData const& map, BuildingMeshData const& buildings);
