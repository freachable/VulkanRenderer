#include "Application.hpp"
#include "splat/compute/SplatComputeSelfTest.hpp"
#include "splat/render/SplatRenderSelfTest.hpp"

#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{
	splat::UpAxis parseUpAxis(std::string_view value)
	{
		if (value == "-y" || value == "negy") return splat::UpAxis::NegY;
		if (value == "y"  || value == "posy") return splat::UpAxis::PosY;
		if (value == "z"  || value == "posz") return splat::UpAxis::PosZ;
		throw std::invalid_argument("Invalid --up value (expected -y, y, or z): " + std::string(value));
	}
}

int main(int argc, char* argv[])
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
		bool runComputeTest = false;
		bool runRenderTest  = false;
		AppConfig config;

		for (int i = 1; i < argc; ++i)
		{
			std::string_view const arg(argv[i]);
			if (arg == "--test-splat-compute")
			{
				runComputeTest = true;
				config.skipSceneLoad = true;
			}
			else if (arg == "--test-splat-render")
			{
				runRenderTest = true;
				config.skipSceneLoad = true;
			}
			else if (arg == "--no-demo")
			{
				config.showDemo = false;
			}
			else if (arg == "--splat")
			{
				if (i + 1 >= argc)
				{
					throw std::invalid_argument("Missing path after --splat");
				}
				config.splatPath = std::filesystem::path(argv[++i]);
			}
			else if (arg == "--up")
			{
				if (i + 1 >= argc)
				{
					throw std::invalid_argument("Missing axis after --up (expected -y, y, or z)");
				}
				config.splatUp = parseUpAxis(argv[++i]);
			}
			else if (arg == "--scale")
			{
				if (i + 1 >= argc)
				{
					throw std::invalid_argument("Missing factor after --scale");
				}
				config.splatScale = std::stof(argv[++i]);
			}
			else
			{
				throw std::invalid_argument("Unknown argument: " + std::string(arg));
			}
		}

		Application app(config);
		if (runComputeTest)
		{
			splat::runComputeSelfTest(app.getVulkanContext());
		}
		else if (runRenderTest)
		{
			splat::runRenderSelfTest(app.getVulkanContext());
		}
		else
		{
			app.run();
		}
	}
	catch (const std::exception& e)
	{
		std::cerr << e.what() << std::endl;
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
}
