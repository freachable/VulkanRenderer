cmake_minimum_required(VERSION 3.29)

project(VulkanRenderer LANGUAGES CXX)

option(ENABLE_CPP20_MODULE "Enable C++ 20 module support for Vulkan" OFF)

# Scan for C++ module dependencies only if C++ 20 module is enabled
# (CMake would otherwise scan every C++20 source by default)
set(CMAKE_CXX_SCAN_FOR_MODULES ${ENABLE_CPP20_MODULE})

# ---------------------------------------------------------------------------
# Dependencies (all provided by vcpkg, see vcpkg.json)
# ---------------------------------------------------------------------------
find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_package(Vulkan 1.4 REQUIRED)

# vulkan_radix_sort (GPU radix sort of the splats by depth) is not in vcpkg, so it is fetched from GitHub.
include(FetchContent)
FetchContent_Declare(
  vulkan_radix_sort
  GIT_REPOSITORY https://github.com/jaesung-cs/vulkan_radix_sort.git
  GIT_TAG        v0.6.0
)
FetchContent_MakeAvailable(vulkan_radix_sort)

# slangc comes from the vcpkg "shader-slang" host dependency. The hint makes
# sure it wins over a Vulkan SDK or distro copy that might also be on PATH.
find_program(SLANGC_EXECUTABLE slangc
  HINTS "${VCPKG_INSTALLED_DIR}/${VCPKG_HOST_TRIPLET}/tools/shader-slang"
  REQUIRED
)

# Validation layers come from the vcpkg "vulkan-validationlayers" port. The
# loader only finds them through VK_ADD_LAYER_PATH; the app sets that at
# startup (debug builds only) unless it is already set in the environment.
if(WIN32)
  set(VALIDATION_LAYER_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin")
else()
  set(VALIDATION_LAYER_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/vulkan/explicit_layer.d")
endif()

# ---------------------------------------------------------------------------
# Vulkan-Hpp, optionally as a C++20 module
# ---------------------------------------------------------------------------
if(ENABLE_CPP20_MODULE)
  add_library(VulkanCppModule)
  add_library(Vulkan::cppm ALIAS VulkanCppModule)

  target_compile_definitions(VulkanCppModule PUBLIC VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1 VULKAN_HPP_NO_STRUCT_CONSTRUCTORS=1)
  target_include_directories(VulkanCppModule PUBLIC "${Vulkan_INCLUDE_DIR}")
  target_link_libraries(VulkanCppModule PUBLIC Vulkan::Vulkan)

  set_target_properties(VulkanCppModule PROPERTIES CXX_STANDARD 20)

  # Add MSVC-specific compiler options for proper C++ module support
  if(MSVC)
    target_compile_options(VulkanCppModule PRIVATE
      /std:c++latest      # Use latest C++ standard for better module support
      /permissive-        # Standards conformance mode
      /Zc:__cplusplus     # Enable correct __cplusplus macro
      /EHsc               # Enable C++ exception handling
      /Zc:preprocessor    # Use conforming preprocessor
      /translateInclude   # Automatically translate #include to import for standard library
    )
  endif()

  target_sources(VulkanCppModule
    PUBLIC
    FILE_SET cxx_modules TYPE CXX_MODULES
    BASE_DIRS "${Vulkan_INCLUDE_DIR}"
    FILES "${Vulkan_INCLUDE_DIR}/vulkan/vulkan.cppm"
  )
else()
  # Interface library carrying the same settings when modules are disabled
  add_library(VulkanCppModule INTERFACE)
  add_library(Vulkan::cppm ALIAS VulkanCppModule)
  target_link_libraries(VulkanCppModule INTERFACE Vulkan::Vulkan)
  target_compile_definitions(VulkanCppModule
    INTERFACE VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1 VULKAN_HPP_NO_STRUCT_CONSTRUCTORS=1
  )
endif()

# ---------------------------------------------------------------------------
# Output layout: the executable and the compiled shaders live in <build>/bin
# (or <build>/bin/<config> for multi-config generators). The absolute shader
# path is compiled into the app, so it works from any working directory.
# ---------------------------------------------------------------------------
get_property(IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(IS_MULTI_CONFIG)
  set(RUNTIME_DIR "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
else()
  set(RUNTIME_DIR "${CMAKE_BINARY_DIR}/bin")
endif()
set(SHADER_DIR "${RUNTIME_DIR}/shaders")

# ---------------------------------------------------------------------------
# Settings every target shares
# ---------------------------------------------------------------------------
add_library(ProjectSettings INTERFACE)
target_compile_features(ProjectSettings INTERFACE cxx_std_20)
target_include_directories(ProjectSettings INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(ProjectSettings INTERFACE
  # Vulkan's clip-space depth is [0, 1], not OpenGL's [-1, 1]. Must be set before any glm include,
  # and the same in every target, since glm's functions are inline.
  GLM_FORCE_DEPTH_ZERO_TO_ONE

  # MSVC flags std::getenv as deprecated
  $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>
)

# ---------------------------------------------------------------------------
# Asset loading on the CPU (paths, images); no Vulkan
# ---------------------------------------------------------------------------
add_library(Assets STATIC
  src/assets/AssetPaths.cpp
  src/assets/ImageLoader.cpp   # also compiles the stb_image implementation
)
target_link_libraries(Assets
  PUBLIC  ProjectSettings glm::glm
)
# Public: users of Assets may call stb_image directly (map/data/MapLoader loads 16-bit heightmaps).
target_include_directories(Assets PUBLIC ${Stb_INCLUDE_DIR})
target_compile_definitions(Assets PRIVATE
  "VR_ASSET_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/assets\""
  "VR_SHADER_DIR=\"${SHADER_DIR}\""
)

# ---------------------------------------------------------------------------
# Map module on the CPU: loading, meshes, culling, OBJ export; no Vulkan.
# Its GPU part (map/render) is MapGpu below.
# ---------------------------------------------------------------------------
add_library(Map STATIC
  src/map/MapScene.cpp
  src/map/data/MapLoader.cpp
  src/map/data/MapSampling.cpp
  src/map/mesh/TerrainMeshData.cpp
  src/map/mesh/TerrainLod.cpp
  src/map/mesh/BuildingMeshData.cpp
  src/map/mesh/BuildingExtrusion.cpp
  src/map/mesh/MeshConversion.cpp
  src/map/culling/MapCulling.cpp
  src/map/export/ObjExport.cpp
)
target_link_libraries(Map
  PUBLIC  Assets
  PRIVATE nlohmann_json::nlohmann_json
)

# ---------------------------------------------------------------------------
# Splat module on the CPU: the scene (file, default file or synthetic cloud), PLY loading; no Vulkan.
# Its GPU part (splat/compute, splat/render) is SplatGpu below.
# ---------------------------------------------------------------------------
add_library(Splat STATIC
  src/splat/SplatScene.cpp
  src/splat/SyntheticSplats.cpp
  src/splat/io/PlyLoader.cpp
)
target_link_libraries(Splat
  PUBLIC  Assets
)

# ---------------------------------------------------------------------------
# Vulkan framework: context, swapchain and frames, GPU resources, pipelines, and what the features are
# built and called with (graphics/renderer). Knows no feature.
# ---------------------------------------------------------------------------
add_library(Graphics STATIC
  src/graphics/vulkan/VulkanContext.cpp
  src/graphics/vulkan/Swapchain.cpp
  src/graphics/vulkan/RenderContext.cpp
  src/graphics/vulkan/Barriers.cpp
  src/graphics/vulkan/ValidationLayers.cpp

  src/graphics/gpu/Buffer.cpp
  src/graphics/gpu/Image.cpp
  src/graphics/gpu/Texture.cpp
  src/graphics/gpu/DepthBuffer.cpp
  src/graphics/gpu/Shader.cpp
  src/graphics/gpu/Pipeline.cpp

  src/graphics/renderer/FrameUniformSets.cpp
  src/graphics/renderer/FrameProfiler.cpp
)
target_link_libraries(Graphics
  PUBLIC  Assets Vulkan::cppm
)
target_compile_definitions(Graphics
  PUBLIC
    # Treat VK_ERROR_OUT_OF_DATE_KHR as a success code. Public: it changes Vulkan-Hpp's inline functions,
    # so every target that includes it must agree.
    VULKAN_HPP_HANDLE_ERROR_OUT_OF_DATE_AS_SUCCESS
    $<$<BOOL:${ENABLE_CPP20_MODULE}>:USE_CPP20_MODULES=1>
  PRIVATE
    "VR_VALIDATION_LAYER_DIR=\"${VALIDATION_LAYER_DIR}\""
)

# ---------------------------------------------------------------------------
# The features' GPU parts, drawn by the Renderer. Their buildUi() uses ImGui.
# ---------------------------------------------------------------------------
add_library(MapGpu STATIC
  src/map/render/MapRenderer.cpp
)
target_link_libraries(MapGpu
  PUBLIC  Map Graphics
  PRIVATE imgui::imgui
)

add_library(SplatGpu STATIC
  src/splat/compute/SplatComputePipeline.cpp
  src/splat/render/SplatRenderer.cpp
)
target_link_libraries(SplatGpu
  PUBLIC  Splat Graphics
  PRIVATE imgui::imgui vk_radix_sort
)

# ---------------------------------------------------------------------------
# Application: window, camera, UI, and the Renderer that owns the features
# ---------------------------------------------------------------------------
add_executable(${PROJECT_NAME}
  src/main.cpp
  src/Application.cpp
  src/Renderer.cpp        # owns the frame resources and the features (MapGpu, SplatGpu, ui/render)

  src/platform/Window.cpp

  src/scene/Camera.cpp

  src/ui/UiContext.cpp
  src/ui/StatsPanel.cpp
  src/ui/render/UiRenderer.cpp
)

set_target_properties(${PROJECT_NAME} PROPERTIES
  CXX_STANDARD 20
  CXX_STANDARD_REQUIRED ON
  RUNTIME_OUTPUT_DIRECTORY "${RUNTIME_DIR}"
)

target_link_libraries(${PROJECT_NAME} PRIVATE
  MapGpu
  SplatGpu
  Graphics
  glfw
  imgui::imgui   # with the GLFW and Vulkan backends (vcpkg features glfw-binding, vulkan-binding)
)

# ---------------------------------------------------------------------------
# Shaders
# ---------------------------------------------------------------------------
set(SHADER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders")
file(GLOB SHADER_INCLUDES CONFIGURE_DEPENDS
  "${SHADER_SOURCE_DIR}/common/*.slang"
  "${SHADER_SOURCE_DIR}/splat/splat_types.slang"
)
set(SHADER_OUTPUTS "")

function(add_slang_shader NAME)
  cmake_parse_arguments(SHADER "" "" "ENTRIES" ${ARGN})
  if(NOT SHADER_ENTRIES)
    set(SHADER_ENTRIES vertMain fragMain)
  endif()

  set(ENTRY_ARGS "")
  foreach(ENTRY IN LISTS SHADER_ENTRIES)
    list(APPEND ENTRY_ARGS -entry ${ENTRY})
  endforeach()

  set(SOURCE "${SHADER_SOURCE_DIR}/${NAME}.slang")
  set(OUTPUT "${SHADER_DIR}/${NAME}.spv")
  get_filename_component(OUTPUT_DIR "${OUTPUT}" DIRECTORY)

  add_custom_command(
    OUTPUT "${OUTPUT}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${OUTPUT_DIR}"
    COMMAND "${SLANGC_EXECUTABLE}" "${SOURCE}" ${ENTRY_ARGS} -I "${SHADER_SOURCE_DIR}" -o "${OUTPUT}"
    DEPENDS "${SOURCE}" ${SHADER_INCLUDES}
    COMMENT "Compiling shader ${NAME}"
    VERBATIM
  )

  set(SHADER_OUTPUTS ${SHADER_OUTPUTS} "${OUTPUT}" PARENT_SCOPE)
endfunction()

# Map shaders, loaded as AssetPaths::getShader("map/terrain") and "map/building".
add_slang_shader(map/terrain)
add_slang_shader(map/building ENTRIES vertMain geomMain fragMain)

# Splat shaders, loaded as AssetPaths::getShader("splat/project") and "splat/render".
add_slang_shader(splat/project ENTRIES computeMain)
add_slang_shader(splat/render)

add_custom_target(Shaders DEPENDS ${SHADER_OUTPUTS})
add_dependencies(${PROJECT_NAME} Shaders)

# ---------------------------------------------------------------------------
# Checks, in tests/. Run with `ctest --test-dir build/windows-debug` (`-LE gpu` skips the GPU ones).
# CPU, no window or GPU: bin/MapCheck [map directory], bin/SplatCheck [file.ply].
# GPU, headless (no window): bin/SplatComputeCheck, bin/SplatRenderCheck.
# ---------------------------------------------------------------------------
add_executable(MapCheck tests/MapCheck.cpp)
target_link_libraries(MapCheck PRIVATE Map)

add_executable(SplatCheck tests/SplatCheck.cpp)
target_link_libraries(SplatCheck PRIVATE Splat)

add_executable(SplatComputeCheck tests/SplatComputeCheck.cpp)
target_link_libraries(SplatComputeCheck PRIVATE SplatGpu)

add_executable(SplatRenderCheck tests/SplatRenderCheck.cpp)
target_link_libraries(SplatRenderCheck PRIVATE SplatGpu)

set(CHECKS MapCheck SplatCheck SplatComputeCheck SplatRenderCheck)
set(GPU_CHECKS SplatComputeCheck SplatRenderCheck)
set_target_properties(${CHECKS} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${RUNTIME_DIR}")
foreach(CHECK IN LISTS GPU_CHECKS)
  add_dependencies(${CHECK} Shaders)
endforeach()

enable_testing()
foreach(CHECK IN LISTS CHECKS)
  add_test(NAME ${CHECK} COMMAND ${CHECK})
endforeach()
set_tests_properties(${GPU_CHECKS} PROPERTIES LABELS gpu)
