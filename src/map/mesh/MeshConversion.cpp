#include "MeshConversion.hpp"

MapMeshData terrainToMapMesh(TerrainMeshData const& terrain)
{
	MapMeshData mesh;
	mesh.vertices.reserve(terrain.vertices.size());
	for (TerrainVertex const& v : terrain.vertices)
	{
		mesh.vertices.push_back({ .position = v.position, .normal = v.normal, .color = glm::vec3(1.0f), .uv = v.uv });
	}
	mesh.indices = terrain.indices;
	return mesh;
}
