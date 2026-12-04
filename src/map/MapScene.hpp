#pragma once

// p1_005 (GitHub #9): entry point of P1's map module. Include this one header to use a map:
//
//     #include "map/MapScene.hpp"
//
//     MapScene const map = loadMapScene(assetDir / "maps" / "sample");
//     Mesh terrain(context, map.terrainMeshData);               // P4: upload, draw with the albedo
//     Texture albedo(context, loadImage(map.data.albedoPath));  // (Mesh/Texture are P4's classes)
//     for (FoliageArea const& area : map.data.foliageAreas)     // P3: where to place foliage splats
//         float ground = sampleTerrainHeight(map.data, area.polygon.front());
//
// The single steps (load, terrain, buildings, conversion) are in data/ and mesh/ if only one is needed.
// World space is Z-up: x east, y north, z up, meters. See docs/data-flow.md.

#include "assets/MeshData.hpp"
#include "map/data/MapData.hpp"
#include "map/data/MapSampling.hpp"
#include "map/mesh/BuildingMesh.hpp"
#include "map/mesh/TerrainMesh.hpp"

#include <filesystem>

struct MapScene
{
	MapData      data;              // size, heights, buildings, foliageAreas (P3), albedoPath (P4 texture)
	TerrainMesh  terrain;           // P1 pipeline: vertices with normals, chunks (index range + AABB) for culling
	BuildingMesh buildings;         // P1 pipeline: geometry shader input, one BuildingDraw (AABB) per building
	MeshData     terrainMeshData;   // For P4's Mesh. Same index order as terrain, so chunk ranges apply
	MeshData     buildingMeshData;  // For P4's Mesh. Buildings extruded on the CPU (roofs + walls)
};

// Loads <directory>/map.json and builds all meshes. Throws std::runtime_error on bad input.
MapScene loadMapScene(std::filesystem::path const& directory);
