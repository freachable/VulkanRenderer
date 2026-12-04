#include "FrameResources.hpp"

#include <utility>

namespace
{
	constexpr vk::DescriptorSetLayoutBinding uniformBufferBinding
	{
		.binding         = 0,
		.descriptorType  = vk::DescriptorType::eUniformBuffer,
		.descriptorCount = 1,
		.stageFlags      = vk::ShaderStageFlagBits::eAll
	};

	vk::raii::DescriptorSet allocateDescriptorSet(VulkanContext const& context,
	                                              vk::raii::DescriptorPool const& descriptorPool,
	                                              vk::raii::DescriptorSetLayout const& descriptorSetLayout,
	                                              Buffer const& uniformBuffer)
	{
		vk::DescriptorSetAllocateInfo allocInfo
		{
			.descriptorPool = descriptorPool,
			.descriptorSetCount = 1,
			.pSetLayouts = &*descriptorSetLayout
		};

		vk::raii::DescriptorSet descriptorSet = std::move(context.getDevice().allocateDescriptorSets(allocInfo).front());

		vk::DescriptorBufferInfo bufferInfo
		{
			.buffer = uniformBuffer.getHandle(),
			.offset = 0,
			.range = sizeof(FrameUniforms)
		};

		vk::WriteDescriptorSet descriptorWrite
		{
			.dstSet = descriptorSet,
			.dstBinding = uniformBufferBinding.binding,
			.dstArrayElement = 0,
			.descriptorCount = 1,
			.descriptorType = uniformBufferBinding.descriptorType,
			.pBufferInfo = &bufferInfo
		};

		context.getDevice().updateDescriptorSets(descriptorWrite, {});
		return descriptorSet;
	}
}

vk::raii::DescriptorSetLayout FrameResources::createDescriptorSetLayout(VulkanContext const& context)
{
	vk::DescriptorSetLayoutCreateInfo layoutInfo
	{
		.bindingCount = 1,
		.pBindings = &uniformBufferBinding
	};

	return vk::raii::DescriptorSetLayout(context.getDevice(), layoutInfo);
}

vk::raii::DescriptorPool FrameResources::createDescriptorPool(VulkanContext const& context, uint32_t frameCount)
{
	vk::DescriptorPoolSize poolSize
	{
		.type = uniformBufferBinding.descriptorType,
		.descriptorCount = frameCount
	};

	vk::DescriptorPoolCreateInfo poolInfo
	{
		.flags = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
		.maxSets = frameCount,
		.poolSizeCount = 1,
		.pPoolSizes = &poolSize
	};

	return vk::raii::DescriptorPool(context.getDevice(), poolInfo);
}

FrameResources::FrameResources(VulkanContext const& context,
                               vk::raii::DescriptorPool const& descriptorPool,
                               vk::raii::DescriptorSetLayout const& descriptorSetLayout)
	: uniformBuffer(Buffer::forUniform(context, sizeof(FrameUniforms)))
	, descriptorSet(allocateDescriptorSet(context, descriptorPool, descriptorSetLayout, uniformBuffer))
{
}
