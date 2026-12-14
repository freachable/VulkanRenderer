// p1_009 (GitHub #13): see MapCulling.hpp.
#include "MapCulling.hpp"

namespace
{
	void append(CullResult& out, uint32_t first, uint32_t count)
	{
		out.drawn += count;
		if (!out.ranges.empty() && out.ranges.back().first + out.ranges.back().count == first)
		{
			out.ranges.back().count += count;
		}
		else
		{
			out.ranges.push_back({ .first = first, .count = count });
		}
	}

	// Item has boundsMin and boundsMax; first and count read its range in the buffer.
	template <typename Item, typename First, typename Count>
	void cull(Frustum const& frustum, std::span<Item const> items, CullResult& out, First first, Count count)
	{
		out.ranges.clear();
		out.visible  = 0;
		out.total    = static_cast<uint32_t>(items.size());
		out.drawn    = 0;
		out.perLevel = {};

		for (Item const& item : items)
		{
			if (!frustum.intersectsAabb(item.boundsMin, item.boundsMax))
			{
				continue;
			}

			out.visible++;
			append(out, first(item), count(item));
		}
	}
}

void cullTerrainChunks(Frustum const& frustum, std::span<TerrainChunk const> chunks, CullResult& out)
{
	cull(frustum, chunks, out,
	     [](TerrainChunk const& c) { return c.firstIndex; },
	     [](TerrainChunk const& c) { return c.indexCount; });
}

void cullBuildings(Frustum const& frustum, std::span<BuildingDraw const> buildings, CullResult& out)
{
	cull(frustum, buildings, out,
	     [](BuildingDraw const& b) { return b.firstVertex; },
	     [](BuildingDraw const& b) { return b.vertexCount; });
}

void cullTerrainLod(Frustum const& frustum, glm::vec3 cameraPosition, std::span<TerrainChunk const> chunks,
                    TerrainLod const& lod, CullResult& out)
{
	out.ranges.clear();
	out.visible  = 0;
	out.total    = static_cast<uint32_t>(chunks.size());
	out.drawn    = 0;
	out.perLevel = {};

	// Level by level, since lod.indices is level-major: neighbouring chunks of one level merge into one draw.
	for (uint32_t level = 0; level < terrainLodLevels; level++)
	{
		for (size_t c = 0; c < chunks.size(); c++)
		{
			TerrainChunk const& chunk = chunks[c];
			if (selectTerrainLodLevel(chunk, cameraPosition) != level || !frustum.intersectsAabb(chunk.boundsMin, chunk.boundsMax))
			{
				continue;
			}

			out.visible++;
			out.perLevel[level]++;
			TerrainLodRange const range = lod.chunkLevels[c][level];
			append(out, range.firstIndex, range.indexCount);
		}
	}
}
