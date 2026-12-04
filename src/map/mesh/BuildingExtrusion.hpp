#pragma once

// p1_008 (GitHub #12): CPU extrusion of the buildings, by the same rules as the geometry shader
// (assets/shaders/mesh/building.slang): a roof per footprint triangle plus one wall per outline edge.
// The GPU extrusion stays the goal of p1_008; this path lets the map be drawn and viewed now.

#include "map/data/MapData.hpp"
#include "map/mesh/BuildingMesh.hpp"
#include "map/mesh/MapMesh.hpp"

MapMesh extrudeBuildings(MapData const& map, BuildingMesh const& buildings);
