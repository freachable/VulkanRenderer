#include "TerrainLod.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace
{
	// The grid lines a chunk uses at a step: start, start + step, ... and always start + count.
	std::vector<uint32_t> gridLines(uint32_t start, uint32_t count, uint32_t step)
	{
		std::vector<uint32_t> lines;
		for (uint32_t k = 0; k < count; k += step)
		{
			lines.push_back(start + k);
		}
		lines.push_back(start + count);
		return lines;
	}
}

TerrainLod buildTerrainLod(TerrainMeshData const& terrain)
{
	TerrainLod lod;
	lod.vertices = terrain.vertices;
	lod.chunkLevels.resize(terrain.chunks.size());

	uint32_t const columns = terrain.columns;
	uint32_t const rows    = terrain.rows;
	auto vertexIndex = [columns](uint32_t i, uint32_t j) { return j * columns + i; };

	// A crack along a shared edge is at most as high as the height range of that edge's vertices, which
	// both chunks next to it contain. So each chunk's own height range is a deep enough skirt.
	lod.skirtDepths.reserve(terrain.chunks.size());
	for (TerrainChunk const& chunk : terrain.chunks)
	{
		lod.skirtDepths.push_back(std::max(1.0f, chunk.boundsMax.z - chunk.boundsMin.z));
	}

	// One lowered copy per chunk and grid vertex on its edge, made when first needed and shared by its levels.
	std::vector<std::unordered_map<uint32_t, uint32_t>> skirtVertices(terrain.chunks.size());
	auto lowered = [&](size_t chunk, uint32_t v)
	{
		auto const [it, inserted] = skirtVertices[chunk].try_emplace(v, static_cast<uint32_t>(lod.vertices.size()));
		if (inserted)
		{
			TerrainVertex copy = terrain.vertices[v];
			copy.position.z -= lod.skirtDepths[chunk];
			lod.vertices.push_back(copy);
		}
		return it->second;
	};

	// A skirt quad below the edge a -> b, in both windings so it shows from either side with
	// back-face culling on. It keeps the edge's normal and uv, so it looks like the terrain next to it.
	auto addSkirt = [&](size_t chunk, uint32_t a, uint32_t b)
	{
		uint32_t const la = lowered(chunk, a);
		uint32_t const lb = lowered(chunk, b);
		lod.indices.insert(lod.indices.end(), { a, la, b, b, la, lb, a, b, la, b, lb, la });
	};

	for (uint32_t level = 0; level < terrainLodLevels; level++)
	{
		uint32_t const step = 1u << level;

		for (size_t c = 0; c < terrain.chunks.size(); c++)
		{
			TerrainChunk const& chunk = terrain.chunks[c];
			uint32_t const first = static_cast<uint32_t>(lod.indices.size());

			std::vector<uint32_t> const xs = gridLines(chunk.cellX, chunk.cellsWide, step);
			std::vector<uint32_t> const ys = gridLines(chunk.cellY, chunk.cellsHigh, step);

			// Surface, counter-clockwise seen from +z as in buildTerrainMesh.
			for (size_t b = 0; b + 1 < ys.size(); b++)
			{
				for (size_t a = 0; a + 1 < xs.size(); a++)
				{
					uint32_t const v00 = vertexIndex(xs[a],     ys[b]);
					uint32_t const v10 = vertexIndex(xs[a + 1], ys[b]);
					uint32_t const v01 = vertexIndex(xs[a],     ys[b + 1]);
					uint32_t const v11 = vertexIndex(xs[a + 1], ys[b + 1]);
					lod.indices.insert(lod.indices.end(), { v00, v01, v10, v10, v01, v11 });
				}
			}

			// Skirts on the edges inside the map; the map's outer border has no neighbour, so no crack.
			bool const north = chunk.cellY > 0;
			bool const south = chunk.cellY + chunk.cellsHigh < rows - 1;
			bool const west  = chunk.cellX > 0;
			bool const east  = chunk.cellX + chunk.cellsWide < columns - 1;

			for (size_t a = 0; a + 1 < xs.size(); a++)
			{
				if (north) addSkirt(c, vertexIndex(xs[a], ys.front()), vertexIndex(xs[a + 1], ys.front()));
				if (south) addSkirt(c, vertexIndex(xs[a], ys.back()),  vertexIndex(xs[a + 1], ys.back()));
			}
			for (size_t b = 0; b + 1 < ys.size(); b++)
			{
				if (west) addSkirt(c, vertexIndex(xs.front(), ys[b]), vertexIndex(xs.front(), ys[b + 1]));
				if (east) addSkirt(c, vertexIndex(xs.back(), ys[b]),  vertexIndex(xs.back(), ys[b + 1]));
			}

			lod.chunkLevels[c][level] = { .first = first, .count = static_cast<uint32_t>(lod.indices.size()) - first };
		}
	}

	return lod;
}

uint32_t selectTerrainLodLevel(TerrainChunk const& chunk, glm::vec3 cameraPosition)
{
	glm::vec3 const closest  = glm::clamp(cameraPosition, chunk.boundsMin, chunk.boundsMax);
	float const     distance = glm::length(cameraPosition - closest);
	float const     size     = std::max(chunk.boundsMax.x - chunk.boundsMin.x, chunk.boundsMax.y - chunk.boundsMin.y);
	float const     fullDetail = 2.0f * size;

	if (distance < fullDetail || fullDetail <= 0.0f)
	{
		return 0;
	}

	uint32_t const level = 1 + static_cast<uint32_t>(std::floor(std::log2(distance / fullDetail)));
	return std::min(level, terrainLodLevels - 1);
}
