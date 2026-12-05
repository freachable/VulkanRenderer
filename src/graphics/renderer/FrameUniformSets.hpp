#pragma once

#include "graphics/gpu/Buffer.hpp"
#include "graphics/renderer/FrameUniforms.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"

#include <cstdint>
#include <vector>

// Set 0: one FrameUniforms buffer and descriptor set per frame in flight, indexed by Frame::frameIndex.
class FrameUniformSets
{
public:
	FrameUniformSets(VulkanContext const& context, uint32_t framesInFlight);

	vk::DescriptorSetLayout getLayout() const { return *layout; }

	// Copies uniforms into this frame's buffer and returns the set that reads it.
	vk::DescriptorSet write(uint32_t frameIndex, FrameUniforms const& uniforms);

private:
	struct Slot
	{
		Buffer                  buffer;
		vk::raii::DescriptorSet set;
	};

	vk::raii::DescriptorSetLayout layout;

	// Declared before slots, so the sets are destroyed before their pool.
	vk::raii::DescriptorPool pool;

	std::vector<Slot> slots;
};
