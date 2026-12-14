#pragma once

#include "graphics/gpu/Shader.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"

#include <cstdint>
#include <span>

enum class DepthMode { Unset, Off, TestAndWrite, TestOnly };
enum class BlendMode { Unset, Opaque, PremultipliedAlpha };
enum class CullMode  { Unset, None, Back, Front };

struct RenderTargetFormats
{
	vk::Format color = vk::Format::eUndefined;
	vk::Format depth = vk::Format::eUndefined;
};

// Empty means no vertex buffer.
struct VertexInput
{
	std::span<vk::VertexInputBindingDescription const>   bindings;
	std::span<vk::VertexInputAttributeDescription const> attributes;
};

struct GraphicsPipelineConfig
{
	RenderTargetFormats                      targets;                  // required
	std::span<vk::DescriptorSetLayout const> descriptorSetLayouts;
	std::span<vk::PushConstantRange const>   pushConstants;
	VertexInput                              vertexInput;
	DepthMode                                depth = DepthMode::Unset; // required
	BlendMode                                blend = BlendMode::Unset; // required
	CullMode                                 cull  = CullMode::Unset;  // required
};

struct ComputePipelineConfig
{
	std::span<vk::DescriptorSetLayout const> descriptorSetLayouts;
	std::span<vk::PushConstantRange const>   pushConstants;
};

// A graphics or compute pipeline together with its layout. Created through the named factories.
class Pipeline
{
public:
	// Renders into one color attachment (plus an optional depth attachment) with dynamic rendering.
	// Viewport and scissor are dynamic: set them while recording. Throws std::invalid_argument for an incomplete config.
	static Pipeline graphics(VulkanContext const& context, Shader const& shader, GraphicsPipelineConfig const& config);

	// Uses the shader's compute stage.
	static Pipeline compute(VulkanContext const& context, Shader const& shader, ComputePipelineConfig const& config);

	Pipeline(Pipeline&&) noexcept = default;
	Pipeline& operator=(Pipeline&&) noexcept = default;
	Pipeline(Pipeline const&) = delete;
	Pipeline& operator=(Pipeline const&) = delete;

	void bind(vk::raii::CommandBuffer const& commandBuffer) const;
	void bindDescriptorSets(vk::raii::CommandBuffer const& commandBuffer,
	                        std::span<vk::DescriptorSet const> sets, uint32_t firstSet = 0) const;

	vk::raii::PipelineLayout const& getLayout() const { return layout; }
	vk::raii::Pipeline const&       getHandle() const { return pipeline; }

private:
	Pipeline(vk::raii::PipelineLayout layout, vk::raii::Pipeline pipeline, vk::PipelineBindPoint bindPoint);

	vk::raii::PipelineLayout layout;
	vk::raii::Pipeline       pipeline;
	vk::PipelineBindPoint    bindPoint;
};
