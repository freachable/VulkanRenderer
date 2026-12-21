#pragma once

// Entry point of the map module. Include this one header to use a map:
//
//     #include "map/MapScene.hpp"
//
//     MapScene const map = loadMapScene(AssetPaths::getMap("sample"));
//     MapRenderer renderer(context, setup, map, {});            // draws it in the opaque phase
//     for (FoliageArea const& area : map.data.foliageAreas)     // where to place foliage splats
//         float ground = sampleTerrainHeight(map.data, area.polygon.front());
//
// The single steps (load, terrain, buildings) are in data/ and mesh/ if only one is needed. Plain indexed
// meshes (CPU-extruded buildings, the terrain as MapMeshData) are built on demand with mesh/BuildingExtrusion
// and mesh/MeshConversion. World space is Z-up: x east, y north, z up, meters. See docs/data-flow.md.

#include "map/data/MapData.hpp"
#include "map/data/MapSampling.hpp"
#include "map/mesh/BuildingMeshData.hpp"
#include "map/mesh/TerrainMeshData.hpp"

#include <filesystem>

struct MapScene
{
	MapData          data;       // size, heights, buildings, foliageAreas, albedoPath
	TerrainMeshData  terrain;    // Vertices with normals, chunks (index range + AABB) for culling
	BuildingMeshData buildings;  // Geometry shader input, one BuildingDraw (AABB) per building
};

// Loads <directory>/map.json and builds the terrain and building meshes. Throws std::runtime_error on bad input.
MapScene loadMapScene(std::filesystem::path const& directory);

// The highest terrain or roof point, in meters (at least 0).
float highestPoint(MapScene const& scene);
