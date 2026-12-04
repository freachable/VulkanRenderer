#pragma once

// p1_006 (GitHub #10): map loader.

#include "map/data/MapData.hpp"

#include <filesystem>

// Loads <directory>/map.json and the files it names (heightmap.png, buildings.json, foliage.json).
// albedo.png is not read, only its path is stored. Throws std::runtime_error on bad input or an
// unsupported format version.
MapData loadMapData(std::filesystem::path const& directory);
