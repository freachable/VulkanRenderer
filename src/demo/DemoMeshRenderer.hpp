#pragma once

#include "graphics/gpu/Mesh.hpp"
#include "graphics/gpu/Pipeline.hpp"
#include "graphics/gpu/Texture.hpp"
#include "graphics/renderer/Feature.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"

// Draws the textured viking room in the opaque phase.
class DemoMeshRenderer
{
public:
	DemoMeshRenderer(VulkanContext const& context, FeatureSetup const& setup);

	void recordOpaque(FeatureFrame const& frame);

private:
	// Declared before pipeline: the pipeline layout is created from it.
	vk::raii::DescriptorSetLayout textureSetLayout; // set 1

	Pipeline pipeline;

	Mesh              mesh;
	Texture           texture;
	vk::raii::Sampler textureSampler;

	// Declared before the set, so the set is destroyed before its pool.
	vk::raii::DescriptorPool textureDescriptorPool;
	vk::raii::DescriptorSet  textureSet;
};
