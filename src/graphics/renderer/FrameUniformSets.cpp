#include "FrameUniformSets.hpp"

#include <cstring>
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

	vk::raii::DescriptorSetLayout createLayout(VulkanContext const& context)
	{
		vk::DescriptorSetLayoutCreateInfo layoutInfo
		{
			.bindingCount = 1,
			.pBindings    = &uniformBufferBinding
		};

		return vk::raii::DescriptorSetLayout(context.getDevice(), layoutInfo);
	}

	vk::raii::DescriptorPool createPool(VulkanContext const& context, uint32_t setCount)
	{
		vk::DescriptorPoolSize poolSize
		{
			.type            = uniformBufferBinding.descriptorType,
			.descriptorCount = setCount
		};

		vk::DescriptorPoolCreateInfo poolInfo
		{
			.flags         = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
			.maxSets       = setCount,
			.poolSizeCount = 1,
			.pPoolSizes    = &poolSize
		};

		return vk::raii::DescriptorPool(context.getDevice(), poolInfo);
	}

	vk::raii::DescriptorSet createSet(VulkanContext const& context,
	                                  vk::raii::DescriptorPool const& pool,
	                                  vk::raii::DescriptorSetLayout const& layout,
	                                  Buffer const& buffer)
	{
		vk::DescriptorSetAllocateInfo allocInfo
		{
			.descriptorPool     = pool,
			.descriptorSetCount = 1,
			.pSetLayouts        = &*layout
		};

		vk::raii::DescriptorSet set = std::move(context.getDevice().allocateDescriptorSets(allocInfo).front());

		vk::DescriptorBufferInfo bufferInfo
		{
			.buffer = buffer.getHandle(),
			.offset = 0,
			.range  = sizeof(FrameUniforms)
		};

		vk::WriteDescriptorSet descriptorWrite
		{
			.dstSet          = set,
			.dstBinding      = uniformBufferBinding.binding,
			.dstArrayElement = 0,
			.descriptorCount = 1,
			.descriptorType  = uniformBufferBinding.descriptorType,
			.pBufferInfo     = &bufferInfo
		};

		context.getDevice().updateDescriptorSets(descriptorWrite, {});
		return set;
	}
}

FrameUniformSets::FrameUniformSets(VulkanContext const& context, uint32_t framesInFlight)
	: layout(createLayout(context))
	, pool(createPool(context, framesInFlight))
{
	slots.reserve(framesInFlight);

	for (uint32_t i = 0; i < framesInFlight; i++)
	{
		Buffer buffer = Buffer::forUniform(context, sizeof(FrameUniforms));
		vk::raii::DescriptorSet set = createSet(context, pool, layout, buffer);
		slots.push_back({ std::move(buffer), std::move(set) });
	}
}

vk::DescriptorSet FrameUniformSets::write(uint32_t frameIndex, FrameUniforms const& uniforms)
{
	Slot const& slot = slots[frameIndex];
	std::memcpy(slot.buffer.getMapped(), &uniforms, sizeof(uniforms));
	return *slot.set;
}
