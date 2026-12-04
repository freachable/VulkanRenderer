#include "Renderer.hpp"

#include "assets/AssetPaths.hpp"
#include "assets/ImageLoader.hpp"
#include "assets/ObjLoader.hpp"
#include "graphics/gpu/Shader.hpp"
#include "graphics/gpu/VertexLayout.hpp"
#include "graphics/vulkan/Barriers.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <utility>

#include <glm/gtc/matrix_transform.hpp>

namespace
{
	glm::vec3 const sunDirection = glm::normalize(glm::vec3(0.3f, 0.4f, 1.0f));

	Pipeline createPipeline(VulkanContext const& context, vk::DescriptorSetLayout frameSetLayout, vk::DescriptorSetLayout textureSetLayout, RenderTargetFormats targets)
	{
		Shader shader(context, AssetPaths::getShader("shader"),
		{
			{ vk::ShaderStageFlagBits::eVertex,   "vertMain" },
			{ vk::ShaderStageFlagBits::eFragment, "fragMain" }
		});

		std::array const setLayouts{ frameSetLayout, textureSetLayout };

		return Pipeline::graphics(context, shader,
		{
			.targets              = targets,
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

	std::vector<FrameResources> createFrames(
		VulkanContext const& context,
		vk::raii::DescriptorPool const& descriptorPool,
		vk::raii::DescriptorSetLayout const& descriptorSetLayout,
		uint32_t framesInFlight
	)
	{
		std::vector<FrameResources> frames;
		frames.reserve(framesInFlight);

		for (uint32_t i = 0; i < framesInFlight; i++)
		{
			frames.emplace_back(context, descriptorPool, descriptorSetLayout);
		}

		return frames;
	}
}

Renderer::Renderer(VulkanContext const& context, RenderContext const& renderContext)
	: depthBuffer(context, renderContext.getSwapchain().getExtent())
	, frameSetLayout(FrameResources::createDescriptorSetLayout(context))
	, textureSetLayout(createTextureSetLayout(context))
	, pipeline(createPipeline(context, *frameSetLayout, *textureSetLayout, { renderContext.getSwapchain().getSurfaceFormat().format, depthBuffer.getFormat() }))
	, mesh(context, loadObj(AssetPaths::getMesh("viking_room.obj")))
	, texture(context, loadImage(AssetPaths::getTexture("viking_room.png")))
	, textureSampler(createTextureSampler(context))
	, textureDescriptorPool(createTextureDescriptorPool(context))
	, frameDescriptorPool(FrameResources::createDescriptorPool(context, renderContext.getFramesInFlight()))
	, textureSet(createTextureSet(context, textureDescriptorPool, textureSetLayout, texture, textureSampler))
	, frames(createFrames(context, frameDescriptorPool, frameSetLayout, renderContext.getFramesInFlight()))
{
}

void Renderer::onSwapchainRecreated(Swapchain const& swapchain)
{
	depthBuffer.recreate(swapchain.getExtent());
}

void Renderer::draw(Frame const& frame, Camera const& camera)
{
	FrameResources& frameResources = frames[frame.frameIndex];

	updateUniformBuffer(frameResources, frame.extent, camera);

	// beginFrame has begun the command buffer and put the image in eColorAttachmentOptimal;
	// endFrame transitions it for presenting and ends the command buffer.
	auto const& commandBuffer = frame.commandBuffer;

	Image const& depthImage = depthBuffer.getImage();

	// The depth image is shared by all frames in flight. Wait for the previous frame's depth writes,
	// then move it to the attachment layout; eUndefined discards the old contents, which get cleared anyway.
	transitionImage(commandBuffer, *depthImage.getHandle(), depthImage.getAspectMask(),
	{
		.oldLayout = vk::ImageLayout::eUndefined,
		.newLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal,
		.srcStage  = vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
		.srcAccess = vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
		.dstStage  = vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
		.dstAccess = vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite
	});

	vk::ClearValue clearColor = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f);

	vk::RenderingAttachmentInfo attachmentInfo =
	{
		.imageView = frame.imageView,
		.imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
		.loadOp = vk::AttachmentLoadOp::eClear,
		.storeOp = vk::AttachmentStoreOp::eStore,
		.clearValue = clearColor
	};

	vk::RenderingAttachmentInfo depthAttachmentInfo =
	{
		.imageView = *depthImage.getView(),
		.imageLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal,
		.loadOp = vk::AttachmentLoadOp::eClear,
		.storeOp = vk::AttachmentStoreOp::eDontCare, // Nothing reads depth after the frame.
		.clearValue = vk::ClearDepthStencilValue(1.0f, 0) // 1.0 = far plane.
	};

	vk::RenderingInfo renderingInfo =
	{
		.renderArea =
		{
			.offset = { 0, 0 },
			.extent = frame.extent
		},
		.layerCount = 1,
		.colorAttachmentCount = 1,
		.pColorAttachments = &attachmentInfo,
		.pDepthAttachment = &depthAttachmentInfo
	};

	commandBuffer.beginRendering(renderingInfo);

	pipeline.bind(commandBuffer);

	mesh.bind(commandBuffer);

	commandBuffer.setViewport(0, vk::Viewport(0.0f, static_cast<float>(frame.extent.height), static_cast<float>(frame.extent.width), -static_cast<float>(frame.extent.height), 0.0f, 1.0f));
	commandBuffer.setScissor(0, vk::Rect2D(vk::Offset2D(0, 0), frame.extent));

	std::array const descriptorSets{ *frameResources.descriptorSet, *textureSet };
	pipeline.bindDescriptorSets(commandBuffer, descriptorSets);
	mesh.draw(commandBuffer);

	commandBuffer.endRendering();
}

void Renderer::updateUniformBuffer(FrameResources& frameResources, vk::Extent2D extent, Camera const& camera)
{
	float const width  = static_cast<float>(extent.width);
	float const height = static_cast<float>(extent.height);

	glm::mat4 const view = camera.getView();
	glm::mat4 const proj = camera.getProjection(width / height);

	FrameUniforms const uniforms
	{
		.view         = view,
		.proj         = proj,
		.viewProj     = proj * view,
		.cameraPos    = glm::vec4(camera.getPosition(), 1.0f),
		// Focal length in pixels: the perspective matrix holds 1 / tan(fov / 2) on its diagonal.
		.viewport     = { width, height, proj[0][0] * width * 0.5f, proj[1][1] * height * 0.5f },
		.sunDirection = glm::vec4(sunDirection, 0.0f)
	};

	std::memcpy(frameResources.uniformBuffer.getMapped(), &uniforms, sizeof(uniforms));
}
