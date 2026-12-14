// p1_009 (GitHub #13): see MapCulling.hpp.
#include "MapCulling.hpp"

namespace
{
	// Item has boundsMin and boundsMax; first and count read its range in the buffer.
	template <typename Item, typename First, typename Count>
	void cull(Frustum const& frustum, std::span<Item const> items, CullResult& out, First first, Count count)
	{
		out.ranges.clear();
		out.visible = 0;
		out.total   = static_cast<uint32_t>(items.size());

		for (Item const& item : items)
		{
			if (!frustum.intersectsAabb(item.boundsMin, item.boundsMax))
			{
				continue;
			}

			out.visible++;
			uint32_t const itemFirst = first(item);
			uint32_t const itemCount = count(item);

			if (!out.ranges.empty() && out.ranges.back().first + out.ranges.back().count == itemFirst)
			{
				out.ranges.back().count += itemCount;
			}
			else
			{
				out.ranges.push_back({ .first = itemFirst, .count = itemCount });
			}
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
