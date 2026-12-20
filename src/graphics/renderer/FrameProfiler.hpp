#pragma once

#include "graphics/renderer/Feature.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"

#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Averaged time of one named scope.
struct ProfileTiming
{
	std::string name;
	float       cpuMs = 0.0f; // Recording the commands, including CPU work such as culling.
	float       gpuMs = 0.0f; // Running them on the GPU; negative if the queue has no timestamps.
};

// Measures named scopes of a frame on the CPU (steady_clock) and the GPU (timestamp queries).
// Knows no feature: the names come from whoever opens the scopes (Renderer::draw()).
//
// Each frame in flight has its own range of queries. Renderer::draw() calls beginFrame() right after the
// frame's fence wait, so the results that slot recorded framesInFlight frames ago are finished and
// are read without stalling. Timings are averaged and published every few frames, so they are
// readable in the UI.
//
// GPU times are approximate per scope: the GPU overlaps work from neighbouring scopes. The time of
// a scope around the whole frame is accurate.
class FrameProfiler
{
public:
	// Ends the scope when destroyed. Must end before the frame's command buffer does.
	class [[nodiscard]] Scope
	{
	public:
		Scope(Scope&& other) noexcept;
		Scope& operator=(Scope&&) = delete;
		Scope(Scope const&) = delete;
		Scope& operator=(Scope const&) = delete;
		~Scope();

	private:
		friend class FrameProfiler;
		Scope(FrameProfiler* profiler, vk::raii::CommandBuffer const* commandBuffer, uint32_t record);

		FrameProfiler*                        profiler;
		vk::raii::CommandBuffer const*        commandBuffer;
		uint32_t                              record;
		std::chrono::steady_clock::time_point cpuStart;
	};

	FrameProfiler(VulkanContext const& context, uint32_t framesInFlight);

	// Scopes point at the profiler, so it stays put.
	FrameProfiler(FrameProfiler const&) = delete;
	FrameProfiler& operator=(FrameProfiler const&) = delete;
	FrameProfiler(FrameProfiler&&) = delete;
	FrameProfiler& operator=(FrameProfiler&&) = delete;

	// Collects what this frame slot measured last time, then resets its queries.
	// Called by Renderer::draw() after the frame's fence wait, outside the rendering pass.
	void beginFrame(vk::raii::CommandBuffer const& commandBuffer, uint32_t frameIndex);

	// Times everything recorded until the scope ends. Scopes may nest. Past maxScopesPerFrame,
	// scopes are timed on the CPU only.
	Scope scope(FeatureFrame const& frame, std::string_view name);

	// Averaged over framesPerAverage frames, in the order the scopes were first opened.
	// Empty until that many frames have been measured.
	std::span<ProfileTiming const> getTimings() const { return timings; }
	bool hasGpuTimestamps() const { return gpuTimestamps; }

	static constexpr uint32_t framesPerAverage = 30;

private:
	static constexpr uint32_t maxScopesPerFrame = 32;
	static constexpr uint32_t noQuery           = ~0u;

	struct Record
	{
		std::string name;
		uint32_t    firstQuery = noQuery; // Begin timestamp; the end timestamp is the next query.
		float       cpuMs      = 0.0f;
	};

	struct Sum
	{
		std::string name;
		double      cpuMs = 0.0;
		double      gpuMs = 0.0;
	};

	void endScope(Scope const& scope);
	void collect(uint32_t frameIndex);
	void addToSums(std::string const& name, float cpuMs, float gpuMs);

	bool                gpuTimestamps = false; // False if the graphics queue has no timestamps.
	vk::raii::QueryPool queryPool = nullptr;
	double              nsPerTick = 0.0;
	uint64_t            tickMask  = 0;       // Only timestampValidBits of a timestamp are valid.

	std::vector<std::vector<Record>> records; // Per frame in flight.
	uint32_t                         currentFrame = 0;

	std::vector<Sum>           sums;
	uint32_t                   summedFrames = 0;
	std::vector<ProfileTiming> timings;
};
