#include "Application.hpp"
#include "assets/AssetPaths.hpp"
#include "graphics/vulkan/ValidationLayers.hpp"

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
		"  map                  a map name under assets/maps, or a map directory (default: sample)\n"
		"  --no-lod             draw every terrain chunk at full detail\n"
		"  --no-map             do not draw the map, and point the camera at the splats\n"
		"  --splat file         a 3DGS .ply file (default: assets/gaussians/scene.ply if it exists, else a synthetic cloud)\n"
		"  --up axis            the .ply's up axis: -y (default, COLMAP), y or z\n"
		"  --scale factor       scales the .ply (default: 1)\n";

	PlyUpAxis parseUpAxis(std::string_view value)
	{
		if (value == "-y" || value == "negy") return PlyUpAxis::NegY;
		if (value == "y"  || value == "posy") return PlyUpAxis::PosY;
		if (value == "z"  || value == "posz") return PlyUpAxis::PosZ;
		throw std::invalid_argument("invalid --up " + std::string(value) + " (expected -y, y or z)\n" + usage);
	}

	ApplicationConfig parseArguments(int argc, char** argv)
	{
		ApplicationConfig config;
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
		return config;
	}
}

int main(int argc, char** argv)
{
	if (Application::enableValidationLayers)
	{
		useBundledValidationLayers();
	}

	try
	{
		Application app(parseArguments(argc, argv));
		app.run();
	}
	catch (const std::exception& e)
	{
		std::cerr << e.what() << std::endl;
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
}
