// P2
#pragma once

#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"

#include <cstring>
#include <vector>

namespace splat
{
	// Copies `count` elements of type T from a device-local buffer (with eTransferSrc) to CPU memory.
	// Blocks via immediateSubmit; intended for standalone validation/readback tests.
	template <typename T>
	std::vector<T> readbackBuffer(VulkanContext const& context, vk::Buffer srcBuffer, size_t count, vk::DeviceSize srcOffset = 0)
	{
		if (count == 0)
		{
			return {};
		}

		vk::DeviceSize const bytes = sizeof(T) * count;

		vk::BufferCreateInfo stagingInfo
		{
			.size        = bytes,
			.usage       = vk::BufferUsageFlagBits::eTransferDst,
			.sharingMode = vk::SharingMode::eExclusive
		};
		vk::raii::Buffer stagingBuf(context.getDevice(), stagingInfo);

		vk::MemoryRequirements const req = stagingBuf.getMemoryRequirements();
		vk::MemoryAllocateInfo alloc
		{
			.allocationSize  = req.size,
			.memoryTypeIndex = context.findMemoryType(req.memoryTypeBits, vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent)
		};
		vk::raii::DeviceMemory stagingMem(context.getDevice(), alloc);
		stagingBuf.bindMemory(*stagingMem, 0);

		context.immediateSubmit([&](vk::raii::CommandBuffer const& cmd)
		{
			cmd.copyBuffer(srcBuffer, *stagingBuf, vk::BufferCopy{ .srcOffset = srcOffset, .dstOffset = 0, .size = bytes });
		});

		std::vector<T> result(count);
		void* mapped = stagingMem.mapMemory(0, bytes);
		std::memcpy(result.data(), mapped, bytes);
		stagingMem.unmapMemory();
		return result;
	}
}
