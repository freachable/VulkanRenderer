#pragma once

// Debug export, to look at a map in Blender, MeshLab or 3dviewer.net.

#include "map/data/MapData.hpp"
#include "map/mesh/MapMeshData.hpp"

#include <filesystem>

// Writes terrain and buildings as one Wavefront OBJ, plus a .mtl and the albedo copied next to it.
// OBJ is Y-up, so world (x, y, z) is written as (x, z, -y).
void writeMapObj(std::filesystem::path const& objPath, MapData const& map, MapMeshData const& terrain, MapMeshData const& buildings);
