#pragma once

// Helpers for the GPU checks (SplatComputeCheck, SplatRenderCheck): a headless Vulkan context, frame
// uniforms for a test camera, recording a feature as Renderer::draw() would, and buffer readback.

#include "graphics/renderer/Feature.hpp"
#include "graphics/renderer/FrameUniformSets.hpp"
#include "graphics/renderer/FrameUniforms.hpp"
#include "graphics/vulkan/ValidationLayers.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"

#include <array>
#include <cstring>
#include <iostream>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

namespace gpucheck
{
#ifdef NDEBUG
	inline constexpr bool enableValidation = false;
#else
	inline constexpr bool enableValidation = true;
#endif

	// No window or surface. With the device extensions the splats need (vk_radix_sort uses push descriptors).
	inline VulkanContext createHeadlessContext()
	{
		if (enableValidation)
		{
			useBundledValidationLayers();
		}

		static constexpr std::array<char const*, 1> deviceExtensions = { vk::KHRPushDescriptorExtensionName };
		return VulkanContext(VulkanContextConfig
		{
			.enableValidation         = enableValidation,
			.requiredDeviceExtensions = deviceExtensions
		});
	}

	inline void printDevice(VulkanContext const& context, char const* check)
	{
		auto const props = context.getPhysicalDevice().getProperties2<
			vk::PhysicalDeviceProperties2,
			vk::PhysicalDeviceSubgroupProperties>();
		auto const& devProps = props.get<vk::PhysicalDeviceProperties2>().properties;
		auto const& subProps = props.get<vk::PhysicalDeviceSubgroupProperties>();
		std::cout << "[" << check << "] GPU: " << devProps.deviceName.data()
		          << " (subgroupSize=" << subProps.subgroupSize
		          << ", maxSharedMem=" << devProps.limits.maxComputeSharedMemorySize << ")\n";
	}

	// A camera at `eye` looking at `target`, Z-up, 45 degree field of view, clip planes 0.1 to 100 m.
	inline FrameUniforms makeUniforms(glm::vec3 eye, glm::vec3 target, float width = 1280.0f, float height = 720.0f)
	{
		glm::mat4 const view = glm::lookAt(eye, target, glm::vec3(0.0f, 0.0f, 1.0f));
		glm::mat4 const proj = glm::perspective(glm::radians(45.0f), width / height, 0.1f, 100.0f);

		return FrameUniforms
		{
			.view         = view,
			.proj         = proj,
			.viewProj     = proj * view,
			.cameraPos    = glm::vec4(eye, 1.0f),
			.viewport     = glm::vec4(width, height, proj[0][0] * width * 0.5f, proj[1][1] * height * 0.5f),
			.sunDirection = glm::vec4(glm::normalize(glm::vec3(0.3f, 0.4f, 1.0f)), 0.0f)
		};
	}

	// Writes the uniforms to frame slot 0, records `record(FeatureFrame const&)` and waits until the GPU is done.
	template <typename Record>
	void submitFrame(VulkanContext const& context, FrameUniformSets& uniformSets, FrameUniforms const& uniforms,
	                 vk::Extent2D extent, Record&& record)
	{
		vk::DescriptorSet const frameSet = uniformSets.write(0, uniforms);
		context.immediateSubmit([&](vk::raii::CommandBuffer const& cmd)
		{
			record(FeatureFrame
			{
				.commandBuffer = cmd,
				.frameIndex    = 0,
				.extent        = extent,
				.frameSet      = frameSet,
				.uniforms      = uniforms
			});
		});
	}

	// Copies `count` elements of type T from a device-local buffer (with eTransferSrc) to CPU memory.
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
