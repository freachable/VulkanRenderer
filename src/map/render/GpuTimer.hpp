#pragma once

// p1_010 (GitHub #14): GPU time of spans of commands, measured with timestamp queries.

#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"

#include <cstdint>
#include <vector>

class GpuTimer
{
public:
	GpuTimer(VulkanContext const& context, uint32_t framesInFlight, uint32_t spanCount);

	// Once per frame, outside rendering and before the first begin(). Also fetches the results of the last
	// frame with this index, whose fence must have been waited for.
	void newFrame(vk::raii::CommandBuffer const& commandBuffer, uint32_t frameIndex);

	void begin(vk::raii::CommandBuffer const& commandBuffer, uint32_t span) const;
	void end(vk::raii::CommandBuffer const& commandBuffer, uint32_t span) const;

	// From the results fetched by newFrame(); 0 if the span was not recorded or the queue has no timestamps.
	double getMilliseconds(uint32_t span) const { return milliseconds[span]; }

private:
	uint32_t firstQuery(uint32_t frameIndex) const { return frameIndex * spanCount * 2; }

	uint32_t spanCount;
	double   millisecondsPerTick;
	uint64_t tickMask;      // The valid bits of a timestamp; 0 if the queue has none.
	uint32_t currentFrame = 0;

	vk::raii::QueryPool queryPool;
	std::vector<bool>   frameUsed;
	std::vector<double> milliseconds;
};
