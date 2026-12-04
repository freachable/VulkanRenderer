// p1_006 (GitHub #10): see MapSampling.hpp.
#include "MapSampling.hpp"

#include <algorithm>

glm::vec2 mapWorldToUv(MapData const& map, glm::vec2 xy)
{
	// p1_001: u grows east, v grows south.
	return { (xy.x + map.size.x * 0.5f) / map.size.x, (map.size.y * 0.5f - xy.y) / map.size.y };
}

float sampleTerrainHeight(MapData const& map, glm::vec2 xy)
{
	HeightField const& field = map.heightField;

	glm::vec2 const uv = glm::clamp(mapWorldToUv(map, xy), glm::vec2(0.0f), glm::vec2(1.0f));
	float const fx = uv.x * static_cast<float>(field.width - 1);
	float const fy = uv.y * static_cast<float>(field.height - 1);

	uint32_t const x0 = static_cast<uint32_t>(fx);
	uint32_t const y0 = static_cast<uint32_t>(fy);
	uint32_t const x1 = std::min(x0 + 1, field.width - 1);
	uint32_t const y1 = std::min(y0 + 1, field.height - 1);
	float const tx = fx - static_cast<float>(x0);
	float const ty = fy - static_cast<float>(y0);

	auto at = [&field](uint32_t x, uint32_t y) { return field.heights[static_cast<size_t>(y) * field.width + x]; };

	float const top    = glm::mix(at(x0, y0), at(x1, y0), tx);
	float const bottom = glm::mix(at(x0, y1), at(x1, y1), tx);
	return glm::mix(top, bottom, ty);
}
