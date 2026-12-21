#pragma once

// Points the Vulkan loader at the validation layers that vcpkg builds (VK_ADD_LAYER_PATH), unless
// that variable is already set. Call it before creating a VulkanContext with validation on.
void useBundledValidationLayers();
