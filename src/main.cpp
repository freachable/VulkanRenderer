#include "Application.hpp"
#include "assets/AssetPaths.hpp"
#include "splat/compute/SplatComputeSelfTest.hpp"
#include "splat/render/SplatRenderSelfTest.hpp"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{
	constexpr char const* usage =
		"usage: VulkanRenderer [map] [--no-lod] [--no-map] [--splat file] [--up axis] [--scale factor]\n"
		"                      [--trees file]... [--tree-density factor]\n"
		"                      [--test-splat-compute | --test-splat-render]\n"
		"  map                  a map name under assets/maps, or a map directory (default: sample)\n"
		"  --no-lod             draw every terrain chunk at full detail\n"
		"  --no-map             do not draw the map, and point the camera at the splats\n"
		"  --splat file         a 3DGS .ply file (default: assets/gaussians/scene.ply if it exists, else a synthetic cloud)\n"
		"  --up axis            the .ply's up axis: -y (default, COLMAP), y or z\n"
		"  --scale factor       scales the .ply (default: 1)\n"
		"  --trees file         a Z-up tree .ply to scatter over the map's foliage areas; repeat for variety\n"
		"  --tree-density f     scales how many trees per square meter (default: 1)\n"
		"  --test-splat-compute run the GPU check of the splat projection and sort, then exit\n"
		"  --test-splat-render  run the GPU check of the splat billboards and .ply loader, then exit\n";

	enum class Mode
	{
		Run,
		TestSplatCompute,
		TestSplatRender
	};

	struct Arguments
	{
		ApplicationConfig config;
		Mode              mode = Mode::Run;
	};

	splat::UpAxis parseUpAxis(std::string_view value)
	{
		if (value == "-y" || value == "negy") return splat::UpAxis::NegY;
		if (value == "y"  || value == "posy") return splat::UpAxis::PosY;
		if (value == "z"  || value == "posz") return splat::UpAxis::PosZ;
		throw std::invalid_argument("invalid --up " + std::string(value) + " (expected -y, y or z)\n" + usage);
	}

	Arguments parseArguments(int argc, char** argv)
	{
		Arguments arguments;
		ApplicationConfig& config = arguments.config;
		std::string_view map = "sample";

		// The value after an option such as --splat.
		auto value = [&](int& i, std::string_view option) -> std::string_view
		{
			if (i + 1 >= argc)
			{
				throw std::invalid_argument("missing value after " + std::string(option) + "\n" + usage);
			}
			return argv[++i];
		};

		for (int i = 1; i < argc; i++)
		{
			std::string_view const arg = argv[i];
			if (arg == "--no-lod")
			{
				config.mapConfig.terrainLod = false;
			}
			else if (arg == "--no-map")
			{
				config.drawMap = false;
			}
			else if (arg == "--splat")
			{
				config.splatPath = std::filesystem::path(value(i, arg));
			}
			else if (arg == "--up")
			{
				config.splatLoad.sourceUp = parseUpAxis(value(i, arg));
			}
			else if (arg == "--scale")
			{
				config.splatLoad.scale = std::stof(std::string(value(i, arg)));
			}
			else if (arg == "--trees")
			{
				config.foliageTemplates.emplace_back(value(i, arg));
			}
			else if (arg == "--tree-density")
			{
				config.foliageDensity = std::stof(std::string(value(i, arg)));
			}
			else if (arg == "--test-splat-compute" || arg == "--test-splat-render")
			{
				arguments.mode    = arg == "--test-splat-compute" ? Mode::TestSplatCompute : Mode::TestSplatRender;
				config.loadSplats = false;
			}
			else if (arg.starts_with("--"))
			{
				throw std::invalid_argument("unknown option " + std::string(arg) + "\n" + usage);
			}
			else
			{
				map = arg;
			}
		}

		std::filesystem::path const directory(map);
		config.mapDirectory = std::filesystem::is_directory(directory) ? directory : AssetPaths::getMap(map);
		return arguments;
	}
}

int main(int argc, char** argv)
{
	if (Application::enableValidationLayers && std::getenv("VK_ADD_LAYER_PATH") == nullptr)
	{
#ifdef _WIN32
		_putenv_s("VK_ADD_LAYER_PATH", VR_VALIDATION_LAYER_DIR);
#else
		setenv("VK_ADD_LAYER_PATH", VR_VALIDATION_LAYER_DIR, 0);
#endif
	}

	try
	{
		Arguments const arguments = parseArguments(argc, argv);
		Application app(arguments.config);

		switch (arguments.mode)
		{
		case Mode::Run:              app.run(); break;
		case Mode::TestSplatCompute: splat::runComputeSelfTest(app.getVulkanContext()); break;
		case Mode::TestSplatRender:  splat::runRenderSelfTest(app.getVulkanContext()); break;
		}
	}
	catch (const std::exception& e)
	{
		std::cerr << e.what() << std::endl;
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
}
