// p1_010 (GitHub #14): see GpuTimer.hpp.
#include "GpuTimer.hpp"

namespace
{
	uint64_t validTimestampBits(VulkanContext const& context)
	{
		uint32_t const bits = context.getPhysicalDevice().getQueueFamilyProperties()[context.getGraphicsQueueFamilyIndex()].timestampValidBits;
		return bits >= 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1;
	}
}

GpuTimer::GpuTimer(VulkanContext const& context, uint32_t framesInFlight, uint32_t spanCount)
	: spanCount(spanCount)
	, millisecondsPerTick(context.getPhysicalDevice().getProperties().limits.timestampPeriod * 1e-6)
	, tickMask(validTimestampBits(context))
	, queryPool(context.getDevice(), vk::QueryPoolCreateInfo
		{
			.queryType  = vk::QueryType::eTimestamp,
			.queryCount = framesInFlight * spanCount * 2
		})
	, frameUsed(framesInFlight, false)
	, milliseconds(spanCount, 0.0)
{
}

void GpuTimer::newFrame(vk::raii::CommandBuffer const& commandBuffer, uint32_t frameIndex)
{
	if (tickMask == 0)
	{
		return;
	}

	currentFrame = frameIndex;
	uint32_t const first = firstQuery(frameIndex);
	uint32_t const count = spanCount * 2;

	if (frameUsed[frameIndex])
	{
		// Per query: the ticks, then whether the query was written.
		auto const [result, values] = queryPool.getResults<uint64_t>(
			first, count, count * 2 * sizeof(uint64_t), 2 * sizeof(uint64_t),
			vk::QueryResultFlagBits::e64 | vk::QueryResultFlagBits::eWithAvailability);

		for (uint32_t span = 0; span < spanCount; span++)
		{
			uint64_t const* const begin = &values[span * 4];
			bool const available = begin[1] != 0 && begin[3] != 0;
			milliseconds[span] = available ? static_cast<double>((begin[2] - begin[0]) & tickMask) * millisecondsPerTick : 0.0;
		}
	}

	commandBuffer.resetQueryPool(*queryPool, first, count);
	frameUsed[frameIndex] = true;
}

// Both timestamps wait until all earlier commands are finished, so a span holds only its own work.
void GpuTimer::begin(vk::raii::CommandBuffer const& commandBuffer, uint32_t span) const
{
	if (tickMask != 0)
	{
		commandBuffer.writeTimestamp2(vk::PipelineStageFlagBits2::eAllCommands, *queryPool, firstQuery(currentFrame) + span * 2);
	}
}

void GpuTimer::end(vk::raii::CommandBuffer const& commandBuffer, uint32_t span) const
{
	if (tickMask != 0)
	{
		commandBuffer.writeTimestamp2(vk::PipelineStageFlagBits2::eAllCommands, *queryPool, firstQuery(currentFrame) + span * 2 + 1);
	}
}
