#include "DemoMeshRenderer.hpp"

#include "assets/AssetPaths.hpp"
#include "assets/ImageLoader.hpp"
#include "assets/ObjLoader.hpp"
#include "graphics/gpu/Shader.hpp"
#include "graphics/gpu/VertexLayout.hpp"

#include <array>
#include <utility>

namespace
{
	constexpr vk::DescriptorSetLayoutBinding textureBinding
	{
		.binding         = 0,
		.descriptorType  = vk::DescriptorType::eCombinedImageSampler,
		.descriptorCount = 1,
		.stageFlags      = vk::ShaderStageFlagBits::eFragment
	};

	vk::raii::DescriptorSetLayout createTextureSetLayout(VulkanContext const& context)
	{
		vk::DescriptorSetLayoutCreateInfo layoutInfo
		{
			.bindingCount = 1,
			.pBindings    = &textureBinding
		};

		return vk::raii::DescriptorSetLayout(context.getDevice(), layoutInfo);
	}

	Pipeline createPipeline(VulkanContext const& context, FeatureSetup const& setup, vk::DescriptorSetLayout textureSetLayout)
	{
		Shader shader(context, AssetPaths::getShader("shader"),
		{
			{ vk::ShaderStageFlagBits::eVertex,   "vertMain" },
			{ vk::ShaderStageFlagBits::eFragment, "fragMain" }
		});

		std::array const setLayouts{ setup.frameSetLayout, textureSetLayout };

		return Pipeline::graphics(context, shader,
		{
			.targets              = setup.formats,
			.descriptorSetLayouts = setLayouts,
			.vertexInput          = meshVertexInput,
			.depth                = DepthMode::TestAndWrite,
			.blend                = BlendMode::Opaque,
			.cull                 = CullMode::Back
		});
	}

	vk::raii::Sampler createTextureSampler(VulkanContext const& context)
	{
		vk::PhysicalDeviceProperties properties = context.getPhysicalDevice().getProperties();

		vk::SamplerCreateInfo samplerInfo
		{
			.magFilter        = vk::Filter::eLinear,
			.minFilter        = vk::Filter::eLinear,
			.mipmapMode       = vk::SamplerMipmapMode::eLinear,
			.addressModeU     = vk::SamplerAddressMode::eRepeat,
			.addressModeV     = vk::SamplerAddressMode::eRepeat,
			.addressModeW     = vk::SamplerAddressMode::eRepeat,
			.mipLodBias       = 0.0f,
			.anisotropyEnable = vk::True,
			.maxAnisotropy    = properties.limits.maxSamplerAnisotropy,
			.compareEnable    = vk::False,
			.compareOp        = vk::CompareOp::eAlways
		};

		return vk::raii::Sampler(context.getDevice(), samplerInfo);
	}

	vk::raii::DescriptorPool createTextureDescriptorPool(VulkanContext const& context)
	{
		vk::DescriptorPoolSize poolSize
		{
			.type            = textureBinding.descriptorType,
			.descriptorCount = 1
		};

		vk::DescriptorPoolCreateInfo poolInfo
		{
			.flags         = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
			.maxSets       = 1,
			.poolSizeCount = 1,
			.pPoolSizes    = &poolSize
		};

		return vk::raii::DescriptorPool(context.getDevice(), poolInfo);
	}

	vk::raii::DescriptorSet createTextureSet(
		VulkanContext const& context,
		vk::raii::DescriptorPool const& descriptorPool,
		vk::raii::DescriptorSetLayout const& descriptorSetLayout,
		Texture const& texture,
		vk::raii::Sampler const& textureSampler
	)
	{
		vk::DescriptorSetAllocateInfo allocInfo
		{
			.descriptorPool     = descriptorPool,
			.descriptorSetCount = 1,
			.pSetLayouts        = &*descriptorSetLayout
		};

		vk::raii::DescriptorSet textureSet = std::move(context.getDevice().allocateDescriptorSets(allocInfo).front());

		vk::DescriptorImageInfo imageInfo
		{
			.sampler     = textureSampler,
			.imageView   = texture.getImage().getView(),
			.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal
		};

		vk::WriteDescriptorSet descriptorWrite
		{
			.dstSet          = textureSet,
			.dstBinding      = textureBinding.binding,
			.descriptorCount = 1,
			.descriptorType  = textureBinding.descriptorType,
			.pImageInfo      = &imageInfo
		};

		context.getDevice().updateDescriptorSets(descriptorWrite, {});
		return textureSet;
	}
}

DemoMeshRenderer::DemoMeshRenderer(VulkanContext const& context, FeatureSetup const& setup)
	: textureSetLayout(createTextureSetLayout(context))
	, pipeline(createPipeline(context, setup, *textureSetLayout))
	, mesh(context, loadObj(AssetPaths::getMesh("viking_room.obj")))
	, texture(context, loadImage(AssetPaths::getTexture("viking_room.png")))
	, textureSampler(createTextureSampler(context))
	, textureDescriptorPool(createTextureDescriptorPool(context))
	, textureSet(createTextureSet(context, textureDescriptorPool, textureSetLayout, texture, textureSampler))
{
}

void DemoMeshRenderer::recordOpaque(FeatureFrame const& frame)
{
	pipeline.bind(frame.commandBuffer);
	mesh.bind(frame.commandBuffer);

	std::array const descriptorSets{ frame.frameSet, *textureSet };
	pipeline.bindDescriptorSets(frame.commandBuffer, descriptorSets);

	mesh.draw(frame.commandBuffer);
}
