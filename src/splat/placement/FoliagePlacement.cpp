#include "splat/placement/FoliagePlacement.hpp"

#include "map/data/MapSampling.hpp"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <string_view>

namespace
{
	// How the trees of an area type look; types from tools/osm_export.py (FOLIAGE_TAGS).
	struct AreaRule
	{
		std::string_view type;
		float            squareMetersPerTree;
		float            minScale;
		float            maxScale;
	};

	constexpr AreaRule areaRules[] =
	{
		{ "wood",        35.0f,  0.8f,  1.2f  },
		{ "forest",      35.0f,  0.8f,  1.2f  },
		{ "park",        90.0f,  0.75f, 1.15f },
		{ "garden",      120.0f, 0.55f, 0.9f  },
		{ "scrub",       60.0f,  0.3f,  0.5f  },  // bushes
		{ "grass",       200.0f, 0.5f,  0.85f },  // a few small trees on lawns and verges
		{ "grassland",   400.0f, 0.5f,  0.9f  },
		{ "golf_course", 400.0f, 0.8f,  1.2f  },
	};

	constexpr AreaRule otherAreas{ "", 150.0f, 0.7f, 1.1f };

	AreaRule const& ruleFor(std::string_view type)
	{
		auto const it = std::ranges::find(areaRules, type, &AreaRule::type);
		return it != std::end(areaRules) ? *it : otherAreas;
	}

	float polygonArea(std::vector<glm::vec2> const& polygon)
	{
		float twiceArea = 0.0f;
		for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++)
		{
			twiceArea += polygon[j].x * polygon[i].y - polygon[i].x * polygon[j].y;
		}
		return 0.5f * std::abs(twiceArea);
	}

	bool insidePolygon(std::vector<glm::vec2> const& polygon, glm::vec2 point)
	{
		bool inside = false;
		for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++)
		{
			glm::vec2 const a = polygon[i];
			glm::vec2 const b = polygon[j];
			if ((a.y > point.y) != (b.y > point.y) && point.x < (b.x - a.x) * (point.y - a.y) / (b.y - a.y) + a.x)
			{
				inside = !inside;
			}
		}
		return inside;
	}

	// Hamilton product of (x, y, z, w) quaternions, as in PlyLoader and project.slang.
	glm::vec4 quatMul(glm::vec4 const& a, glm::vec4 const& b)
	{
		glm::vec3 const av(a), bv(b);
		glm::vec3 const v = a.w * bv + b.w * av + glm::cross(av, bv);
		return { v, a.w * b.w - glm::dot(av, bv) };
	}

	bool hasViewDependentColor(splat::FoliageTemplate const& foliage)
	{
		return std::ranges::any_of(foliage.gaussians, [](Gaussian const& g)
		{
			return std::ranges::any_of(g.f_rest, [](float c) { return c != 0.0f; });
		});
	}

	struct Tree
	{
		glm::vec2 position;
		float     spacing;
	};
}

namespace splat
{
	FoliagePlacement placeFoliage(MapData const& map, std::span<FoliageTemplate const> templates,
	                              FoliagePlacementOptions const& options)
	{
		FoliagePlacement result;
		if (templates.empty() || options.density <= 0.0f)
		{
			return result;
		}

		std::vector<bool> canTurn;
		for (FoliageTemplate const& foliage : templates)
		{
			canTurn.push_back(!hasViewDependentColor(foliage));
		}

		std::mt19937 rng(options.seed);
		auto uniform = [&rng](float min, float max) { return std::uniform_real_distribution<float>(min, max)(rng); };

		std::vector<Tree> trees;
		for (FoliageArea const& area : map.foliageAreas)
		{
			if (area.polygon.size() < 3)
			{
				continue;
			}

			AreaRule const& rule = ruleFor(area.type);

			// Small areas get a tree with the matching probability, so lawns of 30 m² can have one too.
			float const expected = polygonArea(area.polygon) * options.density / rule.squareMetersPerTree;
			uint32_t const count = static_cast<uint32_t>(expected) + (uniform(0.0f, 1.0f) < expected - std::floor(expected) ? 1 : 0);

			// Trees at least this far apart (a bit less than the even spacing, so it still looks random).
			float const spacing = 0.75f * std::sqrt(rule.squareMetersPerTree / options.density);

			uint32_t placed = 0;
			for (uint32_t attempt = 0; placed < count && attempt < 30 * count; attempt++)
			{
				glm::vec2 const position{ uniform(area.boundsMin.x, area.boundsMax.x), uniform(area.boundsMin.y, area.boundsMax.y) };
				if (!insidePolygon(area.polygon, position))
				{
					continue;
				}

				bool const crowded = std::ranges::any_of(trees, [&](Tree const& tree)
				{
					float const minDistance = std::min(spacing, tree.spacing);
					glm::vec2 const d = tree.position - position;
					return glm::dot(d, d) < minDistance * minDistance;
				});
				if (crowded)
				{
					continue;
				}

				trees.push_back({ position, spacing });
				placed++;

				size_t const index = std::uniform_int_distribution<size_t>(0, templates.size() - 1)(rng);
				float const  scale = uniform(rule.minScale, rule.maxScale);
				float const  yaw   = canTurn[index] ? uniform(0.0f, 2.0f * glm::pi<float>()) : 0.0f;

				glm::vec3 const ground(position, sampleTerrainHeight(map, position));
				glm::vec4 const turn(0.0f, 0.0f, std::sin(0.5f * yaw), std::cos(0.5f * yaw));
				float const     c = std::cos(yaw);
				float const     s = std::sin(yaw);

				for (Gaussian g : templates[index].gaussians)
				{
					glm::vec3 const p = g.center * scale;
					g.center   = ground + glm::vec3(c * p.x - s * p.y, s * p.x + c * p.y, p.z);
					g.rotation = glm::normalize(quatMul(turn, g.rotation));
					g.scale   *= scale;
					result.gaussians.push_back(g);
				}
			}
			result.treeCount += placed;
		}

		return result;
	}
}
