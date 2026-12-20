// Checks the map loader, terrain, buildings, loadMapScene and frustum culling on the CPU,
// without a window or GPU. Run: MapCheck [map directory] [--obj out.obj]  (default: assets/maps/sample)
// --obj also writes terrain and CPU-extruded buildings as an OBJ file for Blender or MeshLab.
// Exit code 0 when all checks pass.

#include "assets/AssetPaths.hpp"
#include "map/MapScene.hpp"
#include "map/culling/MapCulling.hpp"
#include "map/data/MapLoader.hpp"
#include "map/export/ObjExport.hpp"
#include "map/mesh/BuildingExtrusion.hpp"
#include "map/mesh/MeshConversion.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>

#include <glm/gtc/matrix_transform.hpp>

namespace
{
	int failures = 0;

	void check(bool condition, std::string const& what)
	{
		if (!condition)
		{
			std::printf("FAIL: %s\n", what.c_str());
			failures++;
		}
	}

	bool near(float a, float b, float epsilon = 1e-3f)
	{
		return std::abs(a - b) <= epsilon;
	}

	bool inside(glm::vec3 p, glm::vec3 boundsMin, glm::vec3 boundsMax)
	{
		return glm::all(glm::greaterThanEqual(p, boundsMin - 1e-3f)) && glm::all(glm::lessThanEqual(p, boundsMax + 1e-3f));
	}

	// World space, texture coordinates and height sampling.
	void checkMapData(MapData const& map)
	{
		glm::vec2 const half = map.size * 0.5f;
		HeightField const& field = map.heightField;

		check(field.width >= 2 && field.height >= 2, "heightmap is at least 2x2");
		check(field.heights.size() == size_t(field.width) * field.height, "heightmap has width * height samples");

		glm::vec2 const uvNorthWest = mapWorldToUv(map, { -half.x, half.y });
		glm::vec2 const uvSouthEast = mapWorldToUv(map, { half.x, -half.y });
		check(near(uvNorthWest.x, 0.0f) && near(uvNorthWest.y, 0.0f), "north-west corner maps to uv (0, 0)");
		check(near(uvSouthEast.x, 1.0f) && near(uvSouthEast.y, 1.0f), "south-east corner maps to uv (1, 1)");

		check(near(sampleTerrainHeight(map, { -half.x, half.y }), field.heights.front()), "north-west height is the first heightmap sample");
		check(near(sampleTerrainHeight(map, { half.x, -half.y }), field.heights.back()), "south-east height is the last heightmap sample");
		check(near(sampleTerrainHeight(map, { -half.x * 2.0f, half.y * 2.0f }), field.heights.front()), "heights outside the map are clamped");

		for (BuildingData const& building : map.buildings)
		{
			for (glm::vec2 const& p : building.footprint)
			{
				if (std::abs(p.x) > half.x + 1e-2f || std::abs(p.y) > half.y + 1e-2f)
				{
					check(false, "building footprints lie inside the map");
					return;
				}
			}
		}
	}

	// Z-up grid, upward normals, counter-clockwise from above, chunk bounds.
	void checkTerrain(MapData const& map)
	{
		TerrainMeshData const mesh = buildTerrainMesh(map);

		check(!mesh.vertices.empty() && mesh.indices.size() % 3 == 0, "terrain has whole triangles");
		check(!mesh.chunks.empty(), "terrain has chunks");

		check(mesh.chunkIndices.size() == mesh.chunks.size(), "one index range per chunk");

		size_t chunkIndices = 0;
		for (size_t c = 0; c < mesh.chunks.size() && c < mesh.chunkIndices.size(); c++)
		{
			TerrainChunk const& chunk = mesh.chunks[c];
			DrawRange const range = mesh.chunkIndices[c];
			chunkIndices += range.count;
			for (uint32_t k = range.first; k < range.first + range.count; k++)
			{
				if (!inside(mesh.vertices[mesh.indices[k]].position, chunk.boundsMin, chunk.boundsMax))
				{
					check(false, "chunk bounds contain their vertices");
					break;
				}
			}
		}
		check(chunkIndices == mesh.indices.size(), "chunks cover all indices exactly once");

		bool normalsUp = true;
		for (TerrainVertex const& v : mesh.vertices)
		{
			normalsUp = normalsUp && v.normal.z > 0.0f && near(glm::length(v.normal), 1.0f);
		}
		check(normalsUp, "terrain normals are unit length and point up (+z)");

		bool counterClockwise = true;
		for (size_t k = 0; k < mesh.indices.size(); k += 3)
		{
			glm::vec3 const a = mesh.vertices[mesh.indices[k]].position;
			glm::vec3 const b = mesh.vertices[mesh.indices[k + 1]].position;
			glm::vec3 const c = mesh.vertices[mesh.indices[k + 2]].position;
			counterClockwise = counterClockwise && glm::cross(b - a, c - a).z > 0.0f;
		}
		check(counterClockwise, "terrain triangles are counter-clockwise seen from above");

		// The north-west vertex sits at row 0, column 0 of the heightmap.
		glm::vec3 const first = mesh.vertices.front().position;
		check(near(first.x, -map.size.x * 0.5f) && near(first.y, map.size.y * 0.5f), "first terrain vertex is the north-west corner");

		std::printf("terrain:   %zu vertices, %zu triangles, %zu chunks\n", mesh.vertices.size(), mesh.indices.size() / 3, mesh.chunks.size());
	}

	// Geometry shader input, counter-clockwise from above, walls on the outline only.
	void checkBuildings(MapData const& map)
	{
		BuildingMeshData const mesh = buildBuildingMesh(map);

		check(mesh.buildings.size() <= map.buildings.size(), "no more draws than buildings");
		check(map.buildings.empty() || !mesh.buildings.empty(), "buildings are not all dropped");

		size_t walls = 0;
		bool counterClockwise = true;
		bool roofsAboveBase = true;
		bool boundsOk = true;
		bool aboveGround = true;
		for (BuildingDraw const& draw : mesh.buildings)
		{
			check(draw.vertices.count % 3 == 0 && draw.vertices.count > 0, "building draws hold whole triangles");
			for (uint32_t k = draw.vertices.first; k + 2 < draw.vertices.first + draw.vertices.count; k += 3)
			{
				BuildingVertex const& a = mesh.vertices[k];
				BuildingVertex const& b = mesh.vertices[k + 1];
				BuildingVertex const& c = mesh.vertices[k + 2];
				glm::vec2 const u = b.footprint - a.footprint;
				glm::vec2 const v = c.footprint - a.footprint;
				counterClockwise = counterClockwise && u.x * v.y - u.y * v.x > 0.0f;
			}
			for (uint32_t k = draw.vertices.first; k < draw.vertices.first + draw.vertices.count; k++)
			{
				BuildingVertex const& v = mesh.vertices[k];
				roofsAboveBase = roofsAboveBase && v.roofHeight > v.baseHeight;
				boundsOk = boundsOk && inside({ v.footprint, v.baseHeight }, draw.boundsMin, draw.boundsMax)
				                    && inside({ v.footprint, v.roofHeight }, draw.boundsMin, draw.boundsMax);
				aboveGround = aboveGround && v.roofHeight > sampleTerrainHeight(map, v.footprint);
				walls += v.wallMask > 0.5f ? 1 : 0;
			}
		}
		check(counterClockwise, "building triangles are counter-clockwise seen from above");
		check(roofsAboveBase, "roofs are above the wall bottoms");
		check(boundsOk, "building bounds contain roof and base");
		check(aboveGround, "roofs are above the terrain");

		// Every footprint outline edge gets exactly one wall.
		size_t outlineEdges = 0;
		for (BuildingData const& building : map.buildings)
		{
			outlineEdges += building.footprint.size() >= 3 && building.height > 0.0f ? building.footprint.size() : 0;
		}
		check(walls == outlineEdges, "one wall per outline edge (" + std::to_string(walls) + " walls, " + std::to_string(outlineEdges) + " edges)");

		std::printf("buildings: %zu of %zu drawn, %zu vertices, %zu walls\n", mesh.buildings.size(), map.buildings.size(), mesh.vertices.size(), walls);
	}

	// CPU extrusion, every triangle faces along its normal (outwards / up).
	void checkMapMesh(MapMeshData const& mesh, char const* what)
	{
		bool facing = true;
		for (size_t k = 0; k + 2 < mesh.indices.size(); k += 3)
		{
			MapMeshVertex const& a = mesh.vertices[mesh.indices[k]];
			glm::vec3 const faceNormal = glm::cross(mesh.vertices[mesh.indices[k + 1]].position - a.position,
			                                        mesh.vertices[mesh.indices[k + 2]].position - a.position);
			facing = facing && glm::dot(faceNormal, a.normal) > 0.0f;
		}
		check(facing, std::string(what) + " triangles are counter-clockwise seen from their normal side");
	}

	// Frustum culling of chunks and buildings, and merging of neighbouring draws.
	void checkCulling(MapData const& map)
	{
		TerrainMeshData const terrain = buildTerrainMesh(map);
		BuildingMeshData const buildings = buildBuildingMesh(map);
		float const extent = std::max(map.size.x, map.size.y);
		glm::mat4 const proj = glm::perspective(glm::radians(90.0f), 1.0f, 1.0f, 10.0f * extent);

		auto cullFrom = [&](glm::vec3 eye, glm::vec3 target, glm::vec3 up, CullResult& chunks, CullResult& houses)
		{
			Frustum const frustum = Frustum::fromViewProjection(proj * glm::lookAt(eye, target, up));
			cullTerrainChunks(frustum, terrain, chunks);
			cullBuildings(frustum, buildings.buildings, houses);
		};

		CullResult chunks, houses;

		// High above the center, looking down: everything is visible and merges into one draw each.
		cullFrom({ 0.0f, 0.0f, 2.0f * extent }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, chunks, houses);
		check(chunks.visible == chunks.total && chunks.ranges.size() == 1, "culling: from above, all chunks visible in one draw");
		check(houses.visible == houses.total && houses.ranges.size() <= 1, "culling: from above, all buildings visible in one draw");
		check(chunks.ranges.empty() || chunks.ranges[0].count == terrain.indices.size(), "culling: one draw covers all terrain indices");

		// Above the map, looking up: nothing is visible.
		cullFrom({ 0.0f, 0.0f, 2.0f * extent }, { 0.0f, 0.0f, 3.0f * extent }, { 0.0f, 1.0f, 0.0f }, chunks, houses);
		check(chunks.visible == 0 && houses.visible == 0 && chunks.ranges.empty(), "culling: looking away, nothing visible");

		// At the center, looking east: the western chunks are culled.
		cullFrom({ 0.0f, 0.0f, 100.0f }, { 1.0f, 0.0f, 100.0f }, { 0.0f, 0.0f, 1.0f }, chunks, houses);
		check(chunks.visible > 0 && chunks.visible < chunks.total, "culling: looking east, only part of the terrain visible");

		std::printf("culling:   looking east from the center, %u/%u chunks in %zu draws, %u/%u buildings in %zu draws\n",
		            chunks.visible, chunks.total, chunks.ranges.size(), houses.visible, houses.total, houses.ranges.size());
	}

	// Terrain LOD index lists, skirts and level selection.
	void checkTerrainLod(MapData const& map)
	{
		TerrainMeshData const terrain = buildTerrainMesh(map);
		TerrainLod const lod = buildTerrainLod(terrain);

		check(lod.chunkLevels.size() == terrain.chunks.size(), "LOD: one entry per chunk");
		check(lod.indices.size() % 3 == 0, "LOD: whole triangles");

		bool inRange = true;
		for (uint32_t index : lod.indices)
		{
			inRange = inRange && index < lod.vertices.size();
		}
		check(inRange, "LOD: indices point at existing vertices");

		float highest = terrain.vertices.front().position.z;
		for (TerrainVertex const& v : terrain.vertices)
		{
			highest = std::max(highest, v.position.z);
		}
		bool skirtsBelow = true;
		for (size_t v = terrain.vertices.size(); v < lod.vertices.size(); v++)
		{
			skirtsBelow = skirtsBelow && lod.vertices[v].position.z <= highest - 1.0f + 1e-3f;
		}
		check(lod.vertices.size() > terrain.vertices.size() || terrain.chunks.size() == 1, "LOD: skirt vertices exist between chunks");
		check(skirtsBelow, "LOD: skirt vertices hang below the terrain");

		bool depthsOk = lod.skirtDepths.size() == terrain.chunks.size();
		for (size_t c = 0; depthsOk && c < terrain.chunks.size(); c++)
		{
			float const range = terrain.chunks[c].boundsMax.z - terrain.chunks[c].boundsMin.z;
			depthsOk = lod.skirtDepths[c] >= 1.0f && lod.skirtDepths[c] >= range;
		}
		check(depthsOk, "LOD: each chunk's skirts are at least 1 m and its height range deep");

		// With LOD off, every visible chunk is drawn at level 0.
		{
			glm::vec3 const eye{ 0.0f, 0.0f, 2.0f * std::max(map.size.x, map.size.y) };
			glm::mat4 const viewProj = glm::perspective(glm::radians(90.0f), 1.0f, 1.0f, 10.0f * eye.z)
			                         * glm::lookAt(eye, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
			CullResult result;
			cullTerrainLod(Frustum::fromViewProjection(viewProj), eye, terrain.chunks, lod, false, result);
			check(result.perLevel[0] == result.visible && result.visible == result.total, "LOD off: all chunks at level 0");
		}

		// Level 0 holds the full chunk surface; each coarser level has fewer indices, levels are stored in order.
		size_t totals[terrainLodLevels] = {};
		bool coarser = true;
		bool levelMajor = true;
		for (size_t c = 0; c < terrain.chunks.size(); c++)
		{
			check(lod.chunkLevels[c][0].count >= terrain.chunkIndices[c].count, "LOD: level 0 has the full chunk surface");
			for (uint32_t level = 0; level < terrainLodLevels; level++)
			{
				totals[level] += lod.chunkLevels[c][level].count;
				if (level > 0)
				{
					coarser = coarser && lod.chunkLevels[c][level].count < lod.chunkLevels[c][level - 1].count;
					levelMajor = levelMajor && lod.chunkLevels[c][level].first > lod.chunkLevels[c][level - 1].first;
				}
			}
		}
		check(coarser, "LOD: every level has fewer indices than the one before");
		check(levelMajor, "LOD: index lists are stored level by level");

		// Selection: on top of a chunk full detail, far away the coarsest level.
		TerrainChunk const& chunk = terrain.chunks.front();
		glm::vec3 const center = (chunk.boundsMin + chunk.boundsMax) * 0.5f;
		float const extent = std::max(map.size.x, map.size.y);
		check(selectTerrainLodLevel(chunk, center + glm::vec3(0.0f, 0.0f, 10.0f)) == 0, "LOD: level 0 right above a chunk");
		check(selectTerrainLodLevel(chunk, center + glm::vec3(0.0f, 0.0f, 20.0f * extent)) == terrainLodLevels - 1, "LOD: coarsest level far away");

		std::printf("LOD:       triangles per level (whole map, with skirts) %zu / %zu / %zu / %zu, %zu skirt vertices\n",
		            totals[0] / 3, totals[1] / 3, totals[2] / 3, totals[3] / 3, lod.vertices.size() - terrain.vertices.size());
	}

	// Readers reject other format versions.
	void checkVersionRejected()
	{
		std::filesystem::path const directory = std::filesystem::temp_directory_path() / "VulkanRendererMapCheck";
		std::filesystem::create_directories(directory);
		std::ofstream(directory / "map.json") << R"({ "version": 2, "size": [1, 1], "heightRange": [0, 1], "heightmap": "h.png", "albedo": "a.png" })";

		bool rejected = false;
		try
		{
			loadMapData(directory);
		}
		catch (std::exception const&)
		{
			rejected = true;
		}
		std::filesystem::remove_all(directory);
		check(rejected, "format version 2 is rejected");
	}
}

int main(int argc, char** argv)
{
	std::filesystem::path directory;
	std::filesystem::path objPath;
	for (int i = 1; i < argc; i++)
	{
		std::string const arg = argv[i];
		if (arg == "--obj" && i + 1 < argc)
		{
			objPath = argv[++i];
		}
		else
		{
			directory = arg;
		}
	}

	try
	{
		if (directory.empty())
		{
			directory = AssetPaths::getMap("sample");
		}

		MapData const map = loadMapData(directory);
		std::printf("map:       %s, %.0f x %.0f m, heightmap %ux%u, %zu buildings, %zu foliage areas\n",
		            map.name.c_str(), map.size.x, map.size.y, map.heightField.width, map.heightField.height,
		            map.buildings.size(), map.foliageAreas.size());

		checkMapData(map);
		checkTerrain(map);
		checkBuildings(map);
		checkVersionRejected();
		checkCulling(map);
		checkTerrainLod(map);

		MapMeshData const terrain   = terrainToMapMesh(buildTerrainMesh(map));
		MapMeshData const buildings = extrudeBuildings(map, buildBuildingMesh(map));
		checkMapMesh(terrain, "terrain");
		checkMapMesh(buildings, "extruded building");
		std::printf("extruded:  %zu building triangles\n", buildings.indices.size() / 3);

		// Conversion to the renderer's MeshData keeps the chunk index order.
		MeshData const terrainMeshData = toMeshData(terrain);
		check(terrainMeshData.indices == terrain.indices, "toMeshData: terrain keeps the chunk index order");
		check(terrainMeshData.vertices.size() == terrain.vertices.size(), "toMeshData: terrain has all vertices");

		// The entry point gives the same meshes as the single steps.
		MapScene const scene = loadMapScene(directory);
		check(scene.terrain.indices == terrain.indices, "loadMapScene: same terrain as buildTerrainMesh");
		check(scene.buildings.vertices.size() == buildBuildingMesh(map).vertices.size(), "loadMapScene: same buildings as buildBuildingMesh");
		check(highestPoint(scene) >= map.heightField.heights.front(), "loadMapScene: highest point is not below the terrain");

		if (!objPath.empty())
		{
			writeMapObj(objPath, map, terrain, buildings);
			std::printf("wrote %s\n", objPath.string().c_str());
		}
	}
	catch (std::exception const& e)
	{
		std::printf("FAIL: %s\n", e.what());
		return 1;
	}

	std::printf(failures == 0 ? "all checks passed\n" : "%d checks failed\n", failures);
	return failures == 0 ? 0 : 1;
}
