// p1_005 (GitHub #9), p1_008: see MeshConversion.hpp.
#include "MeshConversion.hpp"

MapMesh terrainToMapMesh(TerrainMesh const& terrain)
{
	MapMesh mesh;
	mesh.vertices.reserve(terrain.vertices.size());
	for (TerrainVertex const& v : terrain.vertices)
	{
		mesh.vertices.push_back({ .position = v.position, .normal = v.normal, .color = glm::vec3(1.0f), .uv = v.uv });
	}
	mesh.indices = terrain.indices;
	return mesh;
}

MeshData toMeshData(MapMesh const& mesh)
{
	MeshData data;
	data.vertices.reserve(mesh.vertices.size());
	for (MapMeshVertex const& v : mesh.vertices)
	{
		data.vertices.push_back({ .pos = v.position, .color = v.color, .texCoord = v.uv });
	}
	data.indices = mesh.indices;
	return data;
}
