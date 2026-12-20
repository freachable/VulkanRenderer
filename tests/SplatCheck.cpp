// Checks the splat module on the CPU, without a window or GPU: the PLY loader (two small PLY files
// written to the temp directory, in different property layouts) and the foliage placement (on a small
// test map). Run: SplatCheck [file.ply]  (also loads that file and prints its gaussian count and bounds).
// Exit code 0 when all checks pass.

#include "map/data/MapSampling.hpp"
#include "splat/io/PlyLoader.hpp"
#include "splat/placement/FoliagePlacement.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
	void require(bool condition, std::string const& message)
	{
		if (!condition)
		{
			throw std::runtime_error(message);
		}
	}

	struct TempFileGuard
	{
		std::filesystem::path path;
		~TempFileGuard()
		{
			std::error_code ec;
			std::filesystem::remove(path, ec);
		}
	};

	glm::mat3 quatToMat3(glm::vec4 q)
	{
		q = glm::normalize(q);
		float const x = q.x;
		float const y = q.y;
		float const z = q.z;
		float const w = q.w;
		return glm::mat3(
			glm::vec3(1.0f - 2.0f * (y * y + z * z), 2.0f * (x * y + w * z),        2.0f * (x * z - w * y)),
			glm::vec3(2.0f * (x * y - w * z),        1.0f - 2.0f * (x * x + z * z), 2.0f * (y * z + w * x)),
			glm::vec3(2.0f * (x * z + w * y),        2.0f * (y * z - w * x),        1.0f - 2.0f * (x * x + y * y)));
	}

	glm::vec3 evalSHCpu(Gaussian const& g, glm::vec3 const& dir)
	{
		constexpr float SH_C0   = 0.28209479177387814f;
		constexpr float SH_C1   = 0.4886025119029199f;
		constexpr float SH_C2_0 = 1.0925484305920792f;
		constexpr float SH_C2_1 = -1.0925484305920792f;
		constexpr float SH_C2_2 = 0.31539156525252005f;
		constexpr float SH_C2_3 = -1.0925484305920792f;
		constexpr float SH_C2_4 = 0.5462742152960396f;
		constexpr float SH_C3_0 = -0.5900435899266435f;
		constexpr float SH_C3_1 = 2.890611442640554f;
		constexpr float SH_C3_2 = -0.4570457994644658f;
		constexpr float SH_C3_3 = 0.3731763325901154f;
		constexpr float SH_C3_4 = -0.4570457994644658f;
		constexpr float SH_C3_5 = 1.445305721320277f;
		constexpr float SH_C3_6 = -0.5900435899266435f;

		auto coeff = [&](size_t idx) -> glm::vec3
		{
			return glm::vec3(g.f_rest[idx * 3 + 0], g.f_rest[idx * 3 + 1], g.f_rest[idx * 3 + 2]);
		};

		float const x = dir.x;
		float const y = dir.y;
		float const z = dir.z;
		float const xx = x * x;
		float const yy = y * y;
		float const zz = z * z;
		float const xy = x * y;
		float const yz = y * z;
		float const xz = x * z;

		glm::vec3 res = SH_C0 * g.f_dc;
		res += -SH_C1 * y * coeff(0) + SH_C1 * z * coeff(1) - SH_C1 * x * coeff(2);
		res += SH_C2_0 * xy * coeff(3)
			+ SH_C2_1 * yz * coeff(4)
			+ SH_C2_2 * (2.0f * zz - xx - yy) * coeff(5)
			+ SH_C2_3 * xz * coeff(6)
			+ SH_C2_4 * (xx - yy) * coeff(7);
		res += SH_C3_0 * y * (3.0f * xx - yy) * coeff(8)
			+ SH_C3_1 * xy * z * coeff(9)
			+ SH_C3_2 * y * (4.0f * zz - xx - yy) * coeff(10)
			+ SH_C3_3 * z * (2.0f * zz - 3.0f * xx - 3.0f * yy) * coeff(11)
			+ SH_C3_4 * x * (4.0f * zz - xx - yy) * coeff(12)
			+ SH_C3_5 * z * (xx - yy) * coeff(13)
			+ SH_C3_6 * x * (xx - 3.0f * yy) * coeff(14);
		return res + 0.5f;
	}

	void checkLoader()
	{
		std::filesystem::path const tmpDir = std::filesystem::temp_directory_path();
		TempFileGuard guardA{ tmpDir / "vr_test_splat_a.ply" };
		TempFileGuard guardB{ tmpDir / "vr_test_splat_b.ply" };

		// File A: Inria layout with extra `nx` property, logit opacity, log scale, (w,x,y,z) rot, 45 planar f_rest
		{
			std::ofstream out(guardA.path, std::ios::binary);
			out << "ply\nformat binary_little_endian 1.0\nelement vertex 1\n"
				<< "property float x\nproperty float y\nproperty float z\n"
				<< "property float nx\n"
				<< "property float f_dc_0\nproperty float f_dc_1\nproperty float f_dc_2\n";
			for (int i = 0; i < 45; ++i)
			{
				out << "property float f_rest_" << i << "\n";
			}
			out << "property float opacity\n"
				<< "property float scale_0\nproperty float scale_1\nproperty float scale_2\n"
				<< "property float rot_0\nproperty float rot_1\nproperty float rot_2\nproperty float rot_3\n"
				<< "end_header\n";

			std::vector<float> v;
			v.push_back(1.0f);  // x
			v.push_back(-2.0f); // y
			v.push_back(3.0f);  // z
			v.push_back(99.0f); // nx (ignored)
			v.push_back(0.2f); v.push_back(-0.1f); v.push_back(0.4f); // f_dc
			for (int c = 0; c < 3; ++c)
			{
				for (int k = 0; k < 15; ++k)
				{
					v.push_back(0.03f * static_cast<float>((k + 1) * (c + 1)) * ((k % 2 == 0) ? 1.0f : -1.0f));
				}
			}
			v.push_back(0.0f); // logit opacity -> 0.5
			v.push_back(0.0f); v.push_back(std::log(2.0f)); v.push_back(std::log(0.5f)); // log scales
			// rot_(w,x,y,z) = (0.5, 0.5, 0.5, 0.5)
			v.push_back(0.5f); v.push_back(0.5f); v.push_back(0.5f); v.push_back(0.5f);

			out.write(reinterpret_cast<char const*>(v.data()), static_cast<std::streamsize>(v.size() * sizeof(float)));
		}

		auto const cloudPosZ = splat::loadPly(guardA.path, { .sourceUp = splat::UpAxis::PosZ, .scale = 1.0f });
		auto const cloudNegY = splat::loadPly(guardA.path, { .sourceUp = splat::UpAxis::NegY, .scale = 2.0f });
		auto const cloudPosY = splat::loadPly(guardA.path, { .sourceUp = splat::UpAxis::PosY, .scale = 1.0f });

		require(cloudNegY.gaussians.size() == 1, "Expected 1 gaussian from File A");
		Gaussian const& gZ    = cloudPosZ.gaussians[0];
		Gaussian const& gNegY = cloudNegY.gaussians[0];
		Gaussian const& gPosY = cloudPosY.gaussians[0];

		require(glm::length(gNegY.center - glm::vec3(2.0f, 6.0f, 4.0f)) < 1e-5f, "NegY center/scale mismatch");
		require(glm::length(gNegY.scale - glm::vec3(2.0f, 4.0f, 1.0f)) < 1e-5f, "NegY exp scale mismatch");
		require(std::abs(gNegY.opacity - 0.5f) < 1e-5f, "Logit opacity sigmoid mismatch");

		// Verify rotation equivalence: R(q_world) == R_x(-90) * R(q_orig)
		glm::mat3 const rxNeg90(
			glm::vec3(1.0f,  0.0f, 0.0f),
			glm::vec3(0.0f,  0.0f, -1.0f),
			glm::vec3(0.0f,  1.0f, 0.0f));
		glm::mat3 const expectedR = rxNeg90 * quatToMat3(gZ.rotation);
		glm::mat3 const actualR   = quatToMat3(gNegY.rotation);
		for (int col = 0; col < 3; ++col)
		{
			require(glm::length(expectedR[col] - actualR[col]) < 1e-5f, "NegY quaternion rotation mismatch");
		}

		// Verify SH directional invariance under NegY and PosY rotations
		std::array<glm::vec3, 4> const testDirs = {
			glm::normalize(glm::vec3(0.3f, -0.7f, 0.6f)),
			glm::normalize(glm::vec3(-0.8f, 0.2f, -0.5f)),
			glm::normalize(glm::vec3(0.1f, 0.9f, -0.4f)),
			glm::normalize(glm::vec3(-0.4f, -0.4f, 0.8f))
		};
		for (glm::vec3 const& d : testDirs)
		{
			glm::vec3 const refColor = evalSHCpu(gZ, d);
			glm::vec3 const dNegY(d.x, d.z, -d.y);
			glm::vec3 const dPosY(d.x, -d.z, d.y);
			require(glm::length(evalSHCpu(gNegY, dNegY) - refColor) < 1e-4f, "NegY SH rotation invariance failed");
			require(glm::length(evalSHCpu(gPosY, dPosY) - refColor) < 1e-4f, "PosY SH rotation invariance failed");
		}

		// File B: opacity_linear + degree 0 (no f_rest) + reordered properties
		{
			std::ofstream out(guardB.path, std::ios::binary);
			out << "ply\nformat binary_little_endian 1.0\nelement vertex 1\n"
				<< "property float opacity_linear\n"
				<< "property float z\nproperty float y\nproperty float x\n"
				<< "property float scale_0\nproperty float scale_1\nproperty float scale_2\n"
				<< "property float rot_0\nproperty float rot_1\nproperty float rot_2\nproperty float rot_3\n"
				<< "property float f_dc_0\nproperty float f_dc_1\nproperty float f_dc_2\n"
				<< "end_header\n";
			std::array<float, 14> v = { 0.77f, 0.0f, 0.0f, 0.0f, -1.0f, -1.0f, -1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.1f, 0.2f, 0.3f };
			out.write(reinterpret_cast<char const*>(v.data()), sizeof(v));
		}
		auto const cloudB = splat::loadPly(guardB.path, { .sourceUp = splat::UpAxis::PosZ, .scale = 1.0f });
		require(cloudB.gaussians.size() == 1, "Expected 1 gaussian from File B");
		require(std::abs(cloudB.gaussians[0].opacity - 0.77f) < 1e-5f, "opacity_linear mismatch");
		for (float c : cloudB.gaussians[0].f_rest)
		{
			require(c == 0.0f, "Expected zeroed f_rest for degree-0 PLY");
		}

		std::printf("loader:    binary parsing, activations, up-axis rotation of positions, quaternions and SH\n");
	}

	// A sloped 100 x 100 m map with a 20 x 20 m wood and a 40 x 40 m park, and a two-gaussian "tree".
	void checkFoliagePlacement()
	{
		MapData map;
		map.size = { 100.0f, 100.0f };
		map.heightField = { .width = 2, .height = 2, .heights = { 0.0f, 10.0f, 0.0f, 10.0f } };  // rises to the east

		auto square = [](std::string type, glm::vec2 min, glm::vec2 max)
		{
			return FoliageArea{ std::move(type), { min, { max.x, min.y }, max, { min.x, max.y } }, min, max };
		};
		map.foliageAreas = { square("wood", { -40.0f, -40.0f }, { -20.0f, -20.0f }), square("park", { 0.0f, 0.0f }, { 40.0f, 40.0f }) };

		Gaussian trunk{};
		trunk.rotation = { 0.0f, 0.0f, 0.0f, 1.0f };
		trunk.scale    = glm::vec3(0.1f);
		Gaussian crown = trunk;
		crown.center   = { 1.0f, 0.0f, 4.0f };
		std::vector<splat::FoliageTemplate> const templates = { { { trunk, crown } } };

		splat::FoliagePlacement const placement = splat::placeFoliage(map, templates, { .seed = 3 });

		// 400 m² of wood at 35 m² per tree and 1600 m² of park at 90 m² per tree: about 11 + 18.
		require(placement.treeCount >= 20 && placement.treeCount <= 31, "tree count matches the area densities, got " + std::to_string(placement.treeCount));
		require(placement.gaussians.size() == 2 * placement.treeCount, "two gaussians per tree");

		for (size_t i = 0; i < placement.gaussians.size(); i += 2)
		{
			Gaussian const& base = placement.gaussians[i];
			Gaussian const& top  = placement.gaussians[i + 1];
			glm::vec2 const xy(base.center);
			bool const inWood = xy.x >= -40.0f && xy.x <= -20.0f && xy.y >= -40.0f && xy.y <= -20.0f;
			bool const inPark = xy.x >= 0.0f && xy.x <= 40.0f && xy.y >= 0.0f && xy.y <= 40.0f;
			require(inWood || inPark, "every tree stands in a foliage area");
			require(std::abs(base.center.z - sampleTerrainHeight(map, xy)) < 1e-4f, "every tree stands on the terrain");

			float const scale = base.scale.x / 0.1f;
			require(std::abs(glm::length(top.center - base.center) - scale * std::sqrt(17.0f)) < 1e-3f, "trees are scaled as a whole");
			require(std::abs(top.center.z - base.center.z - 4.0f * scale) < 1e-3f, "trees are turned around Z only");
			require(std::abs(glm::length(top.rotation) - 1.0f) < 1e-4f, "rotations stay unit quaternions");
		}

		splat::FoliagePlacement const again = splat::placeFoliage(map, templates, { .seed = 3 });
		require(again.treeCount == placement.treeCount && again.gaussians[0].center == placement.gaussians[0].center, "same seed, same trees");

		std::printf("foliage:   %u trees in a wood and a park, inside the areas, on the terrain, turned around Z\n", placement.treeCount);
	}

	void checkFile(std::filesystem::path const& path)
	{
		splat::LoadedSplatCloud const cloud = splat::loadPly(path);
		require(!cloud.gaussians.empty(), path.string() + " has gaussians");
		require(cloud.bounds.valid, path.string() + " has valid bounds");

		glm::vec3 const& min = cloud.bounds.min;
		glm::vec3 const& max = cloud.bounds.max;
		std::printf("file:      %zu gaussians, bounds (%.2f, %.2f, %.2f) - (%.2f, %.2f, %.2f)\n",
		            cloud.gaussians.size(), min.x, min.y, min.z, max.x, max.y, max.z);
	}
}

int main(int argc, char** argv)
{
	try
	{
		checkLoader();
		checkFoliagePlacement();
		if (argc > 1)
		{
			checkFile(argv[1]);
		}
	}
	catch (std::exception const& e)
	{
		std::printf("FAIL: %s\n", e.what());
		return 1;
	}

	std::printf("all checks passed\n");
	return 0;
}
