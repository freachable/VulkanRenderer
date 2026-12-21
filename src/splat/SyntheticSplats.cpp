#include "splat/SyntheticSplats.hpp"

#include <random>

Gaussian makeGaussian(glm::vec3 center, glm::vec3 scale, glm::vec4 rotation, float opacity, glm::vec3 f_dc)
{
	Gaussian g{};
	g.center   = center;
	g.rotation = glm::normalize(rotation);
	g.scale    = scale;
	g.opacity  = opacity;
	g.f_dc     = f_dc;
	return g;
}

std::vector<Gaussian> generateRandomSplats(uint32_t count)
{
	std::vector<Gaussian> gaussians;
	gaussians.reserve(count);

	std::mt19937 rng(42);
	std::uniform_real_distribution<float> distDepth(3.0f, 80.0f);
	std::uniform_real_distribution<float> distSpread(-0.35f, 0.35f);
	std::uniform_real_distribution<float> distScale(0.05f, 0.45f);
	std::uniform_real_distribution<float> distQuat(-1.0f, 1.0f);
	std::uniform_real_distribution<float> distOpacity(0.2f, 0.7f); // The GPU check tags one splat with 0.777, so stay below it.
	std::uniform_real_distribution<float> distSh(-0.5f, 0.5f);

	for (uint32_t i = 0; i < count; ++i)
	{
		float const d = distDepth(rng);
		glm::vec3 const pos(distSpread(rng) * d * 0.5f, d, 2.0f + distSpread(rng) * d * 0.4f);
		glm::vec3 const scale(distScale(rng), distScale(rng), distScale(rng));

		glm::vec4 q(distQuat(rng), distQuat(rng), distQuat(rng), distQuat(rng));
		if (glm::dot(q, q) < 1e-6f)
		{
			q = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		}

		Gaussian g = makeGaussian(pos, scale, q, distOpacity(rng), { distSh(rng), distSh(rng), distSh(rng) });
		for (size_t k = 0; k < 45; ++k)
		{
			g.f_rest[k] = distSh(rng) * 0.2f;
		}
		gaussians.push_back(g);
	}
	return gaussians;
}
