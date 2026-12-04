#pragma once

#include "graphics/gpu/DepthBuffer.hpp"
#include "graphics/gpu/Mesh.hpp"
#include "graphics/gpu/Pipeline.hpp"
#include "graphics/gpu/Texture.hpp"
#include "graphics/renderer/FrameResources.hpp"
#include "graphics/vulkan/RenderContext.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "scene/Camera.hpp"

#include <vector>

// Owns what gets drawn: the pipeline, the mesh and its per-frame uniforms.
// The RenderContext decides when a frame happens; the Renderer records what goes into it.
class Renderer
{
public:
	// Uses the render context's swapchain format and frame count; it is not kept.
	Renderer(VulkanContext const& context, RenderContext const& renderContext);

	// no move semantics
	Renderer(Renderer const&) = delete;
	Renderer& operator=(Renderer const&) = delete;
	Renderer(Renderer&&) = delete;
	Renderer& operator=(Renderer&&) = delete;

	void draw(Frame const& frame, Camera const& camera);
	void onSwapchainRecreated(Swapchain const& swapchain);

private:
	void updateUniformBuffer(FrameResources& frameResources, vk::Extent2D extent, Camera const& camera);

	// Declared before pipeline: the pipeline is created with its format.
	DepthBuffer depthBuffer;

	// Declared before pipeline: the pipeline layout is created from them.
	vk::raii::DescriptorSetLayout frameSetLayout;   // set 0
	vk::raii::DescriptorSetLayout textureSetLayout; // set 1

	Pipeline pipeline;

	Mesh    mesh;
	Texture texture;

	// Shared by all textures; it only says how they are sampled.
	vk::raii::Sampler textureSampler;

	// Declared before the sets, so they are destroyed before their pools.
	vk::raii::DescriptorPool textureDescriptorPool;
	vk::raii::DescriptorPool frameDescriptorPool;

	vk::raii::DescriptorSet textureSet;

	// One per frame in flight, indexed by Frame::frameIndex.
	std::vector<FrameResources> frames;
};
