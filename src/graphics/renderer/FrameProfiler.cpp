#include "FrameProfiler.hpp"

#include <algorithm>
#include <utility>

namespace
{
	// Waits for each scope's earlier commands, so a scope covers its own work and not what is still
	// running from before it.
	constexpr vk::PipelineStageFlags2 timestampStage = vk::PipelineStageFlagBits2::eAllCommands;

	float millisecondsSince(std::chrono::steady_clock::time_point start)
	{
		return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
	}
}

FrameProfiler::Scope::Scope(FrameProfiler* profiler, vk::raii::CommandBuffer const* commandBuffer, uint32_t record)
	: profiler(profiler)
	, commandBuffer(commandBuffer)
	, record(record)
	, cpuStart(std::chrono::steady_clock::now())
{
}

FrameProfiler::Scope::Scope(Scope&& other) noexcept
	: profiler(std::exchange(other.profiler, nullptr))
	, commandBuffer(other.commandBuffer)
	, record(other.record)
	, cpuStart(other.cpuStart)
{
}

FrameProfiler::Scope::~Scope()
{
	if (profiler != nullptr)
	{
		profiler->endScope(*this);
	}
}

FrameProfiler::FrameProfiler(VulkanContext const& context, uint32_t framesInFlight)
	: records(framesInFlight)
{
	vk::raii::PhysicalDevice const& physicalDevice = context.getPhysicalDevice();

	uint32_t const validBits = physicalDevice.getQueueFamilyProperties()[context.getGraphicsQueueFamilyIndex()].timestampValidBits;
	if (validBits == 0)
	{
		return; // CPU times only.
	}

	gpuTimestamps = true;
	nsPerTick     = physicalDevice.getProperties().limits.timestampPeriod;
	tickMask      = validBits >= 64 ? ~uint64_t{ 0 } : (uint64_t{ 1 } << validBits) - 1;
	queryPool     = vk::raii::QueryPool(context.getDevice(), vk::QueryPoolCreateInfo
	{
		.queryType  = vk::QueryType::eTimestamp,
		.queryCount = framesInFlight * maxScopesPerFrame * 2
	});
}

void FrameProfiler::beginFrame(vk::raii::CommandBuffer const& commandBuffer, uint32_t frameIndex)
{
	collect(frameIndex);
	currentFrame = frameIndex;

	if (gpuTimestamps)
	{
		commandBuffer.resetQueryPool(*queryPool, frameIndex * maxScopesPerFrame * 2, maxScopesPerFrame * 2);
	}
}

FrameProfiler::Scope FrameProfiler::scope(FeatureFrame const& frame, std::string_view name)
{
	std::vector<Record>& frameRecords = records[currentFrame];
	uint32_t const       index        = static_cast<uint32_t>(frameRecords.size());

	Record record{ .name = std::string(name) };
	if (gpuTimestamps && index < maxScopesPerFrame)
	{
		record.firstQuery = (currentFrame * maxScopesPerFrame + index) * 2;
		frame.commandBuffer.writeTimestamp2(timestampStage, *queryPool, record.firstQuery);
	}

	frameRecords.push_back(std::move(record));
	return Scope(this, &frame.commandBuffer, index);
}

void FrameProfiler::endScope(Scope const& scope)
{
	Record& record = records[currentFrame][scope.record];
	record.cpuMs = millisecondsSince(scope.cpuStart);

	if (record.firstQuery != noQuery)
	{
		scope.commandBuffer->writeTimestamp2(timestampStage, *queryPool, record.firstQuery + 1);
	}
}

void FrameProfiler::collect(uint32_t frameIndex)
{
	std::vector<Record>& frameRecords = records[frameIndex];
	if (frameRecords.empty())
	{
		return; // This slot has not recorded a frame yet.
	}

	uint32_t const        firstQuery = frameIndex * maxScopesPerFrame * 2;
	std::vector<uint64_t> ticks;
	if (gpuTimestamps)
	{
		uint32_t const queryCount = std::min(static_cast<uint32_t>(frameRecords.size()), maxScopesPerFrame) * 2;

		// The frame's fence has signaled, so the results are there and eWait returns at once.
		ticks = queryPool.getResults<uint64_t>(firstQuery, queryCount, queryCount * sizeof(uint64_t), sizeof(uint64_t),
		                                       vk::QueryResultFlagBits::e64 | vk::QueryResultFlagBits::eWait).value;
	}

	for (Record const& record : frameRecords)
	{
		float gpuMs = -1.0f;
		if (record.firstQuery != noQuery)
		{
			uint32_t const begin   = record.firstQuery - firstQuery;
			uint64_t const elapsed = (ticks[begin + 1] - ticks[begin]) & tickMask;
			gpuMs = static_cast<float>(static_cast<double>(elapsed) * nsPerTick * 1e-6);
		}

		addToSums(record.name, record.cpuMs, gpuMs);
	}
	frameRecords.clear();

	if (++summedFrames < framesPerAverage)
	{
		return;
	}

	timings.clear();
	for (Sum const& sum : sums)
	{
		timings.push_back(
		{
			.name  = sum.name,
			.cpuMs = static_cast<float>(sum.cpuMs / framesPerAverage),
			.gpuMs = static_cast<float>(sum.gpuMs / framesPerAverage)
		});
	}

	sums.clear();
	summedFrames = 0;
}

void FrameProfiler::addToSums(std::string const& name, float cpuMs, float gpuMs)
{
	auto it = std::ranges::find(sums, name, &Sum::name);
	if (it == sums.end())
	{
		it = sums.insert(sums.end(), Sum{ .name = name });
	}

	it->cpuMs += cpuMs;
	it->gpuMs += gpuMs;
}
