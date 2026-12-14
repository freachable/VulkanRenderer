#include "Pipeline.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <utility>

namespace
{
	vk::raii::PipelineLayout createLayout(
		VulkanContext const& context,
		std::span<vk::DescriptorSetLayout const> descriptorSetLayouts,
		std::span<vk::PushConstantRange const> pushConstants
	)
	{
		vk::PipelineLayoutCreateInfo layoutInfo
		{
			.setLayoutCount         = static_cast<uint32_t>(descriptorSetLayouts.size()),
			.pSetLayouts            = descriptorSetLayouts.data(),
			.pushConstantRangeCount = static_cast<uint32_t>(pushConstants.size()),
			.pPushConstantRanges    = pushConstants.data()
		};

		return vk::raii::PipelineLayout(context.getDevice(), layoutInfo);
	}

	void checkConfig(GraphicsPipelineConfig const& config)
	{
		if (config.depth == DepthMode::Unset || config.blend == BlendMode::Unset || config.cull == CullMode::Unset)
		{
			throw std::invalid_argument("GraphicsPipelineConfig: depth, blend and cull must be set");
		}

		if (config.targets.color == vk::Format::eUndefined)
		{
			throw std::invalid_argument("GraphicsPipelineConfig: targets.color must be set");
		}

		if (config.depth != DepthMode::Off && config.targets.depth == vk::Format::eUndefined)
		{
			throw std::invalid_argument("GraphicsPipelineConfig: depth testing needs targets.depth");
		}
	}

	vk::PipelineDepthStencilStateCreateInfo depthStencilState(DepthMode mode)
	{
		bool const test  = mode != DepthMode::Off;
		bool const write = mode == DepthMode::TestAndWrite;

		return
		{
			.depthTestEnable       = test ? vk::True : vk::False,
			.depthWriteEnable      = write ? vk::True : vk::False,
			.depthCompareOp        = vk::CompareOp::eLess, // Closer fragments win; clear depth to 1.0.
			.depthBoundsTestEnable = vk::False,
			.stencilTestEnable     = vk::False
		};
	}

	vk::PipelineColorBlendAttachmentState colorBlendAttachmentState(BlendMode mode)
	{
		vk::ColorComponentFlags const rgba = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;

		if (mode == BlendMode::Opaque)
		{
			return
			{
				.blendEnable    = vk::False,
				.colorWriteMask = rgba
			};
		}

		return
		{
			.blendEnable         = vk::True,
			.srcColorBlendFactor = vk::BlendFactor::eOne,
			.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
			.colorBlendOp        = vk::BlendOp::eAdd,
			.srcAlphaBlendFactor = vk::BlendFactor::eOne,
			.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
			.alphaBlendOp        = vk::BlendOp::eAdd,
			.colorWriteMask      = rgba
		};
	}

	vk::CullModeFlags cullModeFlags(CullMode mode)
	{
		switch (mode)
		{
			case CullMode::Back:  return vk::CullModeFlagBits::eBack;
			case CullMode::Front: return vk::CullModeFlagBits::eFront;
			default:              return vk::CullModeFlagBits::eNone;
		}
	}
}

Pipeline Pipeline::graphics(VulkanContext const& context, Shader const& shader, GraphicsPipelineConfig const& config)
{
	checkConfig(config);

	vk::raii::PipelineLayout pipelineLayout = createLayout(context, config.descriptorSetLayouts, config.pushConstants);

	vk::PipelineVertexInputStateCreateInfo vertexInputInfo
	{
		.vertexBindingDescriptionCount   = static_cast<uint32_t>(config.vertexInput.bindings.size()),
		.pVertexBindingDescriptions      = config.vertexInput.bindings.data(),
		.vertexAttributeDescriptionCount = static_cast<uint32_t>(config.vertexInput.attributes.size()),
		.pVertexAttributeDescriptions    = config.vertexInput.attributes.data()
	};

	vk::PipelineInputAssemblyStateCreateInfo inputAssembly
	{
		.topology = vk::PrimitiveTopology::eTriangleList
	};

	vk::PipelineViewportStateCreateInfo viewportState
	{
		.viewportCount = 1,
		.scissorCount = 1
	};

	vk::PipelineRasterizationStateCreateInfo rasterizer
	{
		.depthClampEnable = vk::False,
		.rasterizerDiscardEnable = vk::False,
		.polygonMode = vk::PolygonMode::eFill,
		.cullMode = cullModeFlags(config.cull),
		.frontFace = vk::FrontFace::eCounterClockwise,
		.depthBiasEnable = vk::False,
		.lineWidth = 1.0f
	};

	vk::PipelineMultisampleStateCreateInfo multisampling
	{
		.rasterizationSamples = vk::SampleCountFlagBits::e1,
		.sampleShadingEnable = vk::False
	};

	vk::PipelineDepthStencilStateCreateInfo depthStencil = depthStencilState(config.depth);

	vk::PipelineColorBlendAttachmentState colorBlendAttachment = colorBlendAttachmentState(config.blend);

	vk::PipelineColorBlendStateCreateInfo colorBlending
	{
		.logicOpEnable = vk::False,
		.logicOp = vk::LogicOp::eCopy,
		.attachmentCount = 1,
		.pAttachments = &colorBlendAttachment
	};

	std::array dynamicStates = { vk::DynamicState::eViewport, vk::DynamicState::eScissor };

	vk::PipelineDynamicStateCreateInfo dynamicState
	{
		.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()),
		.pDynamicStates = dynamicStates.data()
	};

	vk::StructureChain<vk::GraphicsPipelineCreateInfo, vk::PipelineRenderingCreateInfo> pipelineCreateInfoChain =
	{
		{
			.stageCount = static_cast<uint32_t>(shader.getStages().size()),
			.pStages = shader.getStages().data(),
			.pVertexInputState = &vertexInputInfo,
			.pInputAssemblyState = &inputAssembly,
			.pViewportState = &viewportState,
			.pRasterizationState = &rasterizer,
			.pMultisampleState = &multisampling,
			.pDepthStencilState = &depthStencil,
			.pColorBlendState = &colorBlending,
			.pDynamicState = &dynamicState,
			.layout = *pipelineLayout,
			.renderPass = nullptr
		},
		{
			.colorAttachmentCount = 1,
			.pColorAttachmentFormats = &config.targets.color,
			.depthAttachmentFormat = config.targets.depth
		}
	};

	vk::raii::Pipeline handle(context.getDevice(), nullptr, pipelineCreateInfoChain.get<vk::GraphicsPipelineCreateInfo>());

	return Pipeline(std::move(pipelineLayout), std::move(handle), vk::PipelineBindPoint::eGraphics);
}

Pipeline Pipeline::compute(VulkanContext const& context, Shader const& shader, ComputePipelineConfig const& config)
{
	vk::raii::PipelineLayout pipelineLayout = createLayout(context, config.descriptorSetLayouts, config.pushConstants);

	vk::ComputePipelineCreateInfo pipelineInfo
	{
		.stage  = shader.getStage(vk::ShaderStageFlagBits::eCompute),
		.layout = *pipelineLayout
	};

	vk::raii::Pipeline handle(context.getDevice(), nullptr, pipelineInfo);

	return Pipeline(std::move(pipelineLayout), std::move(handle), vk::PipelineBindPoint::eCompute);
}

Pipeline::Pipeline(vk::raii::PipelineLayout layout, vk::raii::Pipeline pipeline, vk::PipelineBindPoint bindPoint)
	: layout(std::move(layout))
	, pipeline(std::move(pipeline))
	, bindPoint(bindPoint)
{
}

void Pipeline::bind(vk::raii::CommandBuffer const& commandBuffer) const
{
	commandBuffer.bindPipeline(bindPoint, *pipeline);
}

void Pipeline::bindDescriptorSets(vk::raii::CommandBuffer const& commandBuffer, std::span<vk::DescriptorSet const> sets, uint32_t firstSet) const
{
	commandBuffer.bindDescriptorSets(bindPoint, *layout, firstSet, sets, nullptr);
}
