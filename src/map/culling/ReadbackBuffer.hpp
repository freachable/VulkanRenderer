#pragma once

// p1_010 (GitHub #14): host-visible copy target, to read GPU results on the CPU.

#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"

#include <cstring>

class ReadbackBuffer
{
public:
	ReadbackBuffer(VulkanContext const& context, vk::DeviceSize size)
	{
		buffer = vk::raii::Buffer(context.getDevice(), vk::BufferCreateInfo
		{
			.size        = size,
			.usage       = vk::BufferUsageFlagBits::eTransferDst,
			.sharingMode = vk::SharingMode::eExclusive
		});

		vk::MemoryRequirements const requirements = buffer.getMemoryRequirements();
		memory = vk::raii::DeviceMemory(context.getDevice(), vk::MemoryAllocateInfo
		{
			.allocationSize  = requirements.size,
			.memoryTypeIndex = context.findMemoryType(requirements.memoryTypeBits,
				vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent)
		});
		buffer.bindMemory(*memory, 0);

		mapped = memory.mapMemory(0, size);
		std::memset(mapped, 0, static_cast<size_t>(size));
	}

	ReadbackBuffer(ReadbackBuffer&&) noexcept = default;
	ReadbackBuffer& operator=(ReadbackBuffer&&) = delete;
	ReadbackBuffer(ReadbackBuffer const&) = delete;
	ReadbackBuffer& operator=(ReadbackBuffer const&) = delete;

	vk::Buffer  getHandle() const { return *buffer; }
	void const* getMapped() const { return mapped; }

private:
	// Declared before the buffer, so the buffer is destroyed before its memory.
	vk::raii::DeviceMemory memory = nullptr;
	vk::raii::Buffer       buffer = nullptr;
	void*                  mapped = nullptr;
};
