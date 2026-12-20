#include "splat/render/SplatRenderer.hpp"

#include "assets/AssetPaths.hpp"
#include "graphics/gpu/Shader.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace
{
	constexpr uint32_t kRenderSet1BindingCount = 2;

	vk::raii::DescriptorSetLayout createRenderSetLayout(VulkanContext const& context)
	{
		std::array<vk::DescriptorSetLayoutBinding, kRenderSet1BindingCount> bindings{};
		for (uint32_t i = 0; i < kRenderSet1BindingCount; ++i)
		{
			bindings[i] = vk::DescriptorSetLayoutBinding
			{
				.binding         = i,
				.descriptorType  = vk::DescriptorType::eStorageBuffer,
				.descriptorCount = 1,
				.stageFlags      = vk::ShaderStageFlagBits::eVertex
			};
		}

		return vk::raii::DescriptorSetLayout(context.getDevice(), vk::DescriptorSetLayoutCreateInfo
		{
			.bindingCount = static_cast<uint32_t>(bindings.size()),
			.pBindings    = bindings.data()
		});
	}

	vk::raii::DescriptorPool createRenderDescriptorPool(VulkanContext const& context)
	{
		vk::DescriptorPoolSize poolSize
		{
			.type            = vk::DescriptorType::eStorageBuffer,
			.descriptorCount = kRenderSet1BindingCount
		};

		return vk::raii::DescriptorPool(context.getDevice(), vk::DescriptorPoolCreateInfo
		{
			.flags         = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
			.maxSets       = 1,
			.poolSizeCount = 1,
			.pPoolSizes    = &poolSize
		});
	}

	vk::raii::DescriptorSet createRenderDescriptorSet(
		VulkanContext const& context,
		vk::raii::DescriptorPool const& pool,
		vk::raii::DescriptorSetLayout const& layout,
		vk::Buffer projectedBuffer,
		vk::Buffer sortedIndicesBuffer)
	{
		vk::DescriptorSetAllocateInfo allocInfo
		{
			.descriptorPool     = *pool,
			.descriptorSetCount = 1,
			.pSetLayouts        = &*layout
		};
		vk::raii::DescriptorSet set = std::move(context.getDevice().allocateDescriptorSets(allocInfo).front());

		std::array<vk::DescriptorBufferInfo, kRenderSet1BindingCount> bufferInfos =
		{
			vk::DescriptorBufferInfo{ .buffer = projectedBuffer,     .offset = 0, .range = vk::WholeSize },
			vk::DescriptorBufferInfo{ .buffer = sortedIndicesBuffer, .offset = 0, .range = vk::WholeSize }
		};

		std::array<vk::WriteDescriptorSet, kRenderSet1BindingCount> writes{};
		for (uint32_t i = 0; i < kRenderSet1BindingCount; ++i)
		{
			writes[i] = vk::WriteDescriptorSet
			{
				.dstSet          = *set,
				.dstBinding      = i,
				.descriptorCount = 1,
				.descriptorType  = vk::DescriptorType::eStorageBuffer,
				.pBufferInfo     = &bufferInfos[i]
			};
		}

		context.getDevice().updateDescriptorSets(writes, {});
		return set;
	}

	Pipeline createRenderPipeline(
		VulkanContext const& context,
		FeatureSetup const& setup,
		vk::DescriptorSetLayout renderSetLayout)
	{
		Shader shader(context, AssetPaths::getShader("splat/render"),
		{
			{ vk::ShaderStageFlagBits::eVertex,   "vertMain" },
			{ vk::ShaderStageFlagBits::eFragment, "fragMain" }
		});

		std::array const setLayouts{ setup.frameSetLayout, renderSetLayout };

		return Pipeline::graphics(context, shader,
		{
			.targets              = setup.formats,
			.descriptorSetLayouts = setLayouts,
			.vertexInput          = {},
			.depth                = DepthMode::TestOnly,
			.blend                = BlendMode::PremultipliedAlpha,
			.cull                 = CullMode::None
		});
	}
}

SplatRenderer::SplatRenderer(VulkanContext const& context, FeatureSetup const& setup, std::span<Gaussian const> gaussians)
	: computePipeline(context, setup.frameSetLayout, std::max<uint32_t>(1u, static_cast<uint32_t>(gaussians.size())))
	, renderSetLayout(createRenderSetLayout(context))
	, renderDescriptorPool(createRenderDescriptorPool(context))
	, renderSet(createRenderDescriptorSet(
		context,
		renderDescriptorPool,
		renderSetLayout,
		computePipeline.getProjectedBuffer(),
		computePipeline.getSortedIndicesBuffer()))
	, renderPipeline(createRenderPipeline(context, setup, *renderSetLayout))
{
	if (!gaussians.empty())
	{
		computePipeline.upload(context, gaussians);
	}
}

void SplatRenderer::upload(VulkanContext const& context, std::span<Gaussian const> gaussians)
{
	computePipeline.upload(context, gaussians);
}

void SplatRenderer::recordCompute(FeatureFrame const& frame) const
{
	computePipeline.recordCompute(frame);
}

void SplatRenderer::recordBlended(FeatureFrame const& frame) const
{
	if (computePipeline.getUploadedCount() == 0)
	{
		return;
	}

	renderPipeline.bind(frame.commandBuffer);

	std::array const descriptorSets{ frame.frameSet, *renderSet };
	renderPipeline.bindDescriptorSets(frame.commandBuffer, descriptorSets);

	frame.commandBuffer.drawIndirect(computePipeline.getIndirectBuffer(), 0, 1, sizeof(DrawIndirectCommand));
}

void SplatRenderer::buildUi() const
{
	ImGui::Text("Gaussians: %u", computePipeline.getUploadedCount());
}
