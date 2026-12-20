#include "MapScene.hpp"

#include "map/data/MapLoader.hpp"

#include <algorithm>

MapScene loadMapScene(std::filesystem::path const& directory)
{
	MapScene scene;
	scene.data      = loadMapData(directory);
	scene.terrain   = buildTerrainMesh(scene.data);
	scene.buildings = buildBuildingMesh(scene.data);
	return scene;
}

float highestPoint(MapScene const& scene)
{
	float height = 0.0f;
	for (TerrainChunk const& chunk : scene.terrain.chunks)
	{
		height = std::max(height, chunk.boundsMax.z);
	}
	for (BuildingDraw const& building : scene.buildings.buildings)
	{
		height = std::max(height, building.boundsMax.z);
	}
	return height;
}
