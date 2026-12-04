// p1_008 (GitHub #12): CPU extrusion of buildings, see BuildingExtrusion.hpp.
#include "BuildingExtrusion.hpp"
#include "map/data/MapSampling.hpp"

MapMesh extrudeBuildings(MapData const& map, BuildingMesh const& buildings)
{
	MapMesh mesh;

	auto addVertex = [&](glm::vec2 footprint, float height, glm::vec3 normal, glm::vec3 color)
	{
		mesh.vertices.push_back(
		{
			.position = { footprint, height },
			.normal   = normal,
			.color    = color,
			.uv       = mapWorldToUv(map, footprint)
		});
		return static_cast<uint32_t>(mesh.vertices.size() - 1);
	};

	// The geometry shader input is a list of footprint triangles, counter-clockwise seen from above.
	for (size_t t = 0; t + 2 < buildings.vertices.size(); t += 3)
	{
		BuildingVertex const* tri = &buildings.vertices[t];
		glm::vec3 const color = tri[0].color;

		// Roof: the triangle at roof height.
		for (int i = 0; i < 3; i++)
		{
			mesh.indices.push_back(addVertex(tri[i].footprint, tri[i].roofHeight, { 0.0f, 0.0f, 1.0f }, color));
		}

		// Walls on outline edges. Edge a -> b runs counter-clockwise seen from above, so the quad
		// (aBottom, bBottom, aTop, bTop) faces outwards.
		for (int i = 0; i < 3; i++)
		{
			if (tri[i].wallMask < 0.5f)
			{
				continue;
			}

			BuildingVertex const& a = tri[i];
			BuildingVertex const& b = tri[(i + 1) % 3];

			glm::vec2 const edge = b.footprint - a.footprint;
			glm::vec3 const normal = glm::normalize(glm::vec3(edge.y, -edge.x, 0.0f));

			uint32_t const aBottom = addVertex(a.footprint, a.baseHeight, normal, color);
			uint32_t const bBottom = addVertex(b.footprint, b.baseHeight, normal, color);
			uint32_t const aTop    = addVertex(a.footprint, a.roofHeight, normal, color);
			uint32_t const bTop    = addVertex(b.footprint, b.roofHeight, normal, color);

			mesh.indices.insert(mesh.indices.end(), { aBottom, bBottom, aTop, aTop, bBottom, bTop });
		}
	}

	return mesh;
}
