#include "graphics/vulkan/ValidationLayers.hpp"

#include <cstdlib>

void useBundledValidationLayers()
{
	if (std::getenv("VK_ADD_LAYER_PATH") != nullptr)
	{
		return;
	}

#ifdef _WIN32
	_putenv_s("VK_ADD_LAYER_PATH", VR_VALIDATION_LAYER_DIR);
#else
	setenv("VK_ADD_LAYER_PATH", VR_VALIDATION_LAYER_DIR, 0);
#endif
}
