// p1_005 (GitHub #9): see MapScene.hpp.
#include "MapScene.hpp"

#include "map/data/MapLoader.hpp"
#include "map/mesh/BuildingExtrusion.hpp"
#include "map/mesh/MeshConversion.hpp"

MapScene loadMapScene(std::filesystem::path const& directory)
{
	MapScene scene;
	scene.data      = loadMapData(directory);
	scene.terrain   = buildTerrainMesh(scene.data);
	scene.buildings = buildBuildingMesh(scene.data);

	scene.terrainMeshData  = toMeshData(terrainToMapMesh(scene.terrain));
	scene.buildingMeshData = toMeshData(extrudeBuildings(scene.data, scene.buildings));
	return scene;
}
