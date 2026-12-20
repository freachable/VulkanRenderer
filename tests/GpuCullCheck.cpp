// p1_010 (GitHub #14): runs the culling compute shader for many cameras and compares its indirect draws with
// the CPU culling (p1_009, p1_014). Run: GpuCullCheck [map directory]  (default: assets/maps/sample)
// Needs a Vulkan GPU; the window it creates for the surface stays hidden. Exit code 0 when all checks pass.

#include "graphics/vulkan/Barriers.hpp"
#include "graphics/vulkan/Vulkan.hpp"
#include "graphics/vulkan/VulkanContext.hpp"
#include "map/MapScene.hpp"
#include "map/culling/GpuCulling.hpp"
#include "map/culling/MapCulling.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>

namespace
{
	int failures = 0;

	void check(bool condition, std::string const& what)
	{
		if (!condition)
		{
			std::printf("FAIL: %s\n", what.c_str());
			failures++;
		}
	}

	struct HiddenWindow
	{
		HiddenWindow()
		{
			if (glfwInit() != GLFW_TRUE)
			{
				throw std::runtime_error("failed to initialize GLFW");
			}
			glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
			glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
			handle = glfwCreateWindow(64, 64, "GpuCullCheck", nullptr, nullptr);
			if (handle == nullptr)
			{
				glfwTerminate();
				throw std::runtime_error("failed to create a window");
			}
		}

		~HiddenWindow()
		{
			glfwDestroyWindow(handle);
			glfwTerminate();
		}

		HiddenWindow(HiddenWindow const&) = delete;
		HiddenWindow& operator=(HiddenWindow const&) = delete;

		GLFWwindow* handle = nullptr;
	};

	VulkanContext createContext(HiddenWindow const& window)
	{
		constexpr std::array<char const*, 1> deviceExtensions{ vk::KHRSwapchainExtensionName };
		uint32_t count = 0;
		char const** const extensions = glfwGetRequiredInstanceExtensions(&count);

		return VulkanContext(VulkanContextConfig
		{
			.appName                    = "GpuCullCheck",
#ifndef NDEBUG
			.enableValidation           = true,
#endif
			.requiredInstanceExtensions = std::span<char const* const>(extensions, count),
			.requiredDeviceExtensions   = deviceExtensions,
			.createSurface              = [&window](VkInstance instance)
			{
				VkSurfaceKHR surface = VK_NULL_HANDLE;
				if (glfwCreateWindowSurface(instance, window.handle, nullptr, &surface) != VK_SUCCESS)
				{
					throw std::runtime_error("failed to create a surface");
				}
				return surface;
			}
		});
	}

	struct View
	{
		std::string name;
		glm::vec3   position;
		glm::vec3   target;
		glm::vec3   up{ 0.0f, 0.0f, 1.0f };
		float       nearDistance = 0.5f;
		float       farDistance  = 0.0f;  // 0: far enough for the whole map.
	};

	std::vector<View> createViews(MapData const& map)
	{
		float const extent = std::max(map.size.x, map.size.y);
		glm::vec3 const north{ 0.0f, 1.0f, 0.0f };

		std::vector<View> views
		{
			{ "from above",        { 0.0f, 0.0f, 2.0f * extent },                  { 0.0f, 0.0f, 0.0f },                  north },
			{ "looking away",      { 0.0f, 0.0f, 2.0f * extent },                  { 0.0f, 0.0f, 3.0f * extent },         north },
			{ "center, east",      { 0.0f, 0.0f, 100.0f },                         { 1.0f, 0.0f, 100.0f } },
			{ "corner, as at start", { -0.45f * map.size.x, -0.45f * map.size.y, 0.4f * extent }, { 0.0f, 0.0f, 0.0f } }
		};

		// Fixed seed: the same cameras in every run.
		std::mt19937 random(14);
		auto const between = [&random](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };
		for (int i = 0; i < 200; i++)
		{
			glm::vec3 const position{ between(-0.8f, 0.8f) * map.size.x, between(-0.8f, 0.8f) * map.size.y, between(2.0f, 0.6f * extent) };
			glm::vec3 const direction{ between(-1.0f, 1.0f), between(-1.0f, 1.0f), between(-0.9f, 0.3f) };
			views.push_back({ .name = "random " + std::to_string(i), .position = position, .target = position + direction });

			// Some cameras have their near or far plane inside the map, so those planes cull too.
			if (i % 4 == 1)
			{
				views.back().farDistance = 0.4f * extent;
			}
			if (i % 4 == 3)
			{
				views.back().nearDistance = 0.3f * extent;
			}
		}
		return views;
	}

	// (first, count) of every draw, sorted: the GPU appends its draws in any order.
	using Draws = std::vector<std::pair<uint32_t, uint32_t>>;

	// One draw per visible item, as the GPU does it. MapCulling merges neighbours, so this repeats its tests.
	Draws expectedTerrain(Frustum const& frustum, glm::vec3 position, TerrainMesh const& terrain, TerrainLod const& lod, bool useLod)
	{
		Draws draws;
		for (size_t c = 0; c < terrain.chunks.size(); c++)
		{
			TerrainChunk const& chunk = terrain.chunks[c];
			if (frustum.intersectsAabb(chunk.boundsMin, chunk.boundsMax))
			{
				TerrainLodRange const range = lod.chunkLevels[c][useLod ? selectTerrainLodLevel(chunk, position) : 0];
				draws.emplace_back(range.firstIndex, range.indexCount);
			}
		}
		std::ranges::sort(draws);
		return draws;
	}

	Draws expectedBuildings(Frustum const& frustum, BuildingMesh const& buildings)
	{
		Draws draws;
		for (BuildingDraw const& building : buildings.buildings)
		{
			if (frustum.intersectsAabb(building.boundsMin, building.boundsMax))
			{
				draws.emplace_back(building.firstVertex, building.vertexCount);
			}
		}
		std::ranges::sort(draws);
		return draws;
	}

	class GpuRun
	{
	public:
		GpuRun(VulkanContext const& context, MapScene const& scene, TerrainLod const& lod)
			: context(context)
			, culling(context, 1, scene.terrain.chunks, lod, scene.buildings.buildings)
			, terrainSize(std::max<size_t>(scene.terrain.chunks.size(), 1) * sizeof(vk::DrawIndexedIndirectCommand))
			, buildingSize(std::max<size_t>(scene.buildings.buildings.size(), 1) * sizeof(vk::DrawIndirectCommand))
			, terrainReadback(context, terrainSize)
			, buildingReadback(context, buildingSize)
		{
		}

		void cull(Frustum const& frustum, glm::vec3 position, bool useLod)
		{
			context.immediateSubmit([&](vk::raii::CommandBuffer const& commandBuffer)
			{
				culling.recordCull(commandBuffer, 0, frustum, position, useLod);
				memoryBarrier(commandBuffer,
				{
					.srcStage  = vk::PipelineStageFlagBits2::eComputeShader,
					.srcAccess = vk::AccessFlagBits2::eShaderStorageWrite,
					.dstStage  = vk::PipelineStageFlagBits2::eTransfer,
					.dstAccess = vk::AccessFlagBits2::eTransferRead
				});
				commandBuffer.copyBuffer(culling.getTerrainCommands(), terrainReadback.getHandle(), vk::BufferCopy(0, 0, terrainSize));
				commandBuffer.copyBuffer(culling.getBuildingCommands(), buildingReadback.getHandle(), vk::BufferCopy(0, 0, buildingSize));
				memoryBarrier(commandBuffer,
				{
					.srcStage  = vk::PipelineStageFlagBits2::eTransfer,
					.srcAccess = vk::AccessFlagBits2::eTransferWrite,
					.dstStage  = vk::PipelineStageFlagBits2::eHost,
					.dstAccess = vk::AccessFlagBits2::eHostRead
				});
			});
			counts = culling.readCounts(0).value();
		}

		Draws terrainDraws(std::string const& name) const
		{
			auto const* commands = static_cast<vk::DrawIndexedIndirectCommand const*>(terrainReadback.getMapped());
			check(counts.terrainDraws * sizeof(*commands) <= terrainSize, name + ": terrain draw count fits the buffer");

			Draws draws;
			for (auto const& command : std::span(commands, std::min<size_t>(counts.terrainDraws, terrainSize / sizeof(*commands))))
			{
				check(command.instanceCount == 1 && command.vertexOffset == 0 && command.firstInstance == 0, name + ": terrain command fields");
				draws.emplace_back(command.firstIndex, command.indexCount);
			}
			std::ranges::sort(draws);
			return draws;
		}

		Draws buildingDraws(std::string const& name) const
		{
			auto const* commands = static_cast<vk::DrawIndirectCommand const*>(buildingReadback.getMapped());
			check(counts.buildingDraws * sizeof(*commands) <= buildingSize, name + ": building draw count fits the buffer");

			Draws draws;
			for (auto const& command : std::span(commands, std::min<size_t>(counts.buildingDraws, buildingSize / sizeof(*commands))))
			{
				check(command.instanceCount == 1 && command.firstInstance == 0, name + ": building command fields");
				draws.emplace_back(command.firstVertex, command.vertexCount);
			}
			std::ranges::sort(draws);
			return draws;
		}

		GpuCullCounts counts;

	private:
		VulkanContext const& context;
		GpuCulling           culling;
		vk::DeviceSize       terrainSize;
		vk::DeviceSize       buildingSize;
		ReadbackBuffer       terrainReadback;
		ReadbackBuffer       buildingReadback;
	};

	void checkViews(VulkanContext const& context, MapScene const& scene)
	{
		TerrainLod const lod = buildTerrainLod(scene.terrain);
		GpuRun gpu(context, scene, lod);

		float const extent = std::max(scene.data.size.x, scene.data.size.y);

		std::vector<View> const views = createViews(scene.data);
		size_t chunks = 0, houses = 0, partial = 0;
		std::array<size_t, terrainLodLevels> perLevel{};

		for (View const& view : views)
		{
			float const farDistance = view.farDistance > 0.0f ? view.farDistance : 4.0f * extent;
			glm::mat4 const proj = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, view.nearDistance, farDistance);
			Frustum const frustum = Frustum::fromViewProjection(proj * glm::lookAt(view.position, view.target, view.up));
			for (bool const useLod : { true, false })
			{
				std::string const name = view.name + (useLod ? "" : ", LOD off");
				gpu.cull(frustum, view.position, useLod);

				check(gpu.terrainDraws(name) == expectedTerrain(frustum, view.position, scene.terrain, lod, useLod), name + ": terrain draws differ from the CPU");
				check(gpu.buildingDraws(name) == expectedBuildings(frustum, scene.buildings), name + ": building draws differ from the CPU");
			}

			// The totals also match what the CPU path of the renderer draws. Needs a cull with LOD.
			gpu.cull(frustum, view.position, true);
			CullResult terrain, buildings;
			cullTerrainLod(frustum, view.position, scene.terrain.chunks, lod, terrain);
			cullBuildings(frustum, scene.buildings.buildings, buildings);
			check(gpu.counts.terrainDraws == terrain.visible && gpu.counts.terrainIndices == terrain.drawn && gpu.counts.perLevel == terrain.perLevel,
			      view.name + ": terrain counts differ from cullTerrainLod");
			check(gpu.counts.buildingDraws == buildings.visible, view.name + ": building count differs from cullBuildings");

			chunks  += terrain.visible;
			houses  += buildings.visible;
			partial += terrain.visible > 0 && terrain.visible < terrain.total ? 1 : 0;
			for (uint32_t level = 0; level < terrainLodLevels; level++)
			{
				perLevel[level] += terrain.perLevel[level];
			}
		}

		// Otherwise the comparison above says little.
		check(partial > views.size() / 4, "enough cameras see only a part of the terrain");
		check(std::ranges::all_of(perLevel, [](size_t count) { return count > 0; }), "every LOD level is used by some camera");

		std::printf("GPU culling: %s, %zu cameras (%zu with partly visible terrain), compared %zu chunk draws (per level %zu/%zu/%zu/%zu) and %zu building draws\n",
		            scene.data.name.c_str(), views.size(), partial, chunks, perLevel[0], perLevel[1], perLevel[2], perLevel[3], houses);
	}
}

int main(int argc, char** argv)
{
#ifndef NDEBUG
	if (std::getenv("VK_ADD_LAYER_PATH") == nullptr)
	{
#ifdef _WIN32
		_putenv_s("VK_ADD_LAYER_PATH", VR_VALIDATION_LAYER_DIR);
#else
		setenv("VK_ADD_LAYER_PATH", VR_VALIDATION_LAYER_DIR, 0);
#endif
	}
#endif

	try
	{
		HiddenWindow const window;
		VulkanContext const context = createContext(window);
		MapScene const scene = loadMapScene(argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path(VR_ASSET_DIR) / "maps" / "sample");

		checkViews(context, scene);

		// A map without buildings must not create empty buffers or dispatch over nothing.
		MapScene empty = scene;
		empty.buildings = {};
		checkViews(context, empty);
	}
	catch (std::exception const& error)
	{
		std::printf("FAIL: %s\n", error.what());
		return 1;
	}

	std::printf(failures == 0 ? "all checks passed\n" : "%d checks failed\n", failures);
	return failures == 0 ? 0 : 1;
}
