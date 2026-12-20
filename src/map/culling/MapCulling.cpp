#include "MapCulling.hpp"

namespace
{
	void reset(CullResult& out, size_t total)
	{
		out.ranges.clear();
		out.visible  = 0;
		out.total    = static_cast<uint32_t>(total);
		out.drawn    = 0;
		out.perLevel = {};
	}

	// Neighbouring ranges in the buffer merge into one draw.
	void append(CullResult& out, DrawRange range)
	{
		out.visible++;
		out.drawn += range.count;
		if (!out.ranges.empty() && out.ranges.back().first + out.ranges.back().count == range.first)
		{
			out.ranges.back().count += range.count;
		}
		else
		{
			out.ranges.push_back(range);
		}
	}
}

void cullTerrainChunks(Frustum const& frustum, TerrainMeshData const& terrain, CullResult& out)
{
	reset(out, terrain.chunks.size());
	for (size_t c = 0; c < terrain.chunks.size(); c++)
	{
		TerrainChunk const& chunk = terrain.chunks[c];
		if (frustum.intersectsAabb(chunk.boundsMin, chunk.boundsMax))
		{
			append(out, terrain.chunkIndices[c]);
		}
	}
}

void cullBuildings(Frustum const& frustum, std::span<BuildingDraw const> buildings, CullResult& out)
{
	reset(out, buildings.size());
	for (BuildingDraw const& building : buildings)
	{
		if (frustum.intersectsAabb(building.boundsMin, building.boundsMax))
		{
			append(out, building.vertices);
		}
	}
}

void cullTerrainLod(Frustum const& frustum, glm::vec3 cameraPosition, std::span<TerrainChunk const> chunks,
                    TerrainLod const& lod, bool selectByDistance, CullResult& out)
{
	reset(out, chunks.size());

	// Level by level, since lod.indices is level-major: neighbouring chunks of one level merge into one draw.
	for (uint32_t level = 0; level < terrainLodLevels; level++)
	{
		for (size_t c = 0; c < chunks.size(); c++)
		{
			TerrainChunk const& chunk = chunks[c];
			uint32_t const chunkLevel = selectByDistance ? selectTerrainLodLevel(chunk, cameraPosition) : 0;
			if (chunkLevel != level || !frustum.intersectsAabb(chunk.boundsMin, chunk.boundsMax))
			{
				continue;
			}

			out.perLevel[level]++;
			append(out, lod.chunkLevels[c][level]);
		}
	}
}
