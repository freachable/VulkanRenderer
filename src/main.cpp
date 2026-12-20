#include "Application.hpp"
#include "assets/AssetPaths.hpp"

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
		"usage: VulkanRenderer [map] [--no-lod]\n"
		"  map       a map name under assets/maps, or a map directory (default: sample)\n"
		"  --no-lod  draw every terrain chunk at full detail\n";

	ApplicationConfig parseArguments(int argc, char** argv)
	{
		ApplicationConfig config;
		std::string_view map = "sample";

		for (int i = 1; i < argc; i++)
		{
			std::string_view const arg = argv[i];
			if (arg == "--no-lod")
			{
				config.mapConfig.terrainLod = false;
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
