# Render flow and pipelines

> The frame flow is the plan for all features; "How features plug in" describes what is built today. Splat structs are in `src/splat/SplatTypes.hpp`.

## One frame

```
CPU   update camera -> FrameUniforms (view, proj, cameraPos, viewport)          [P4]
      build the ImGui frame (UiContext::beginFrame/endFrame)
      cull terrain chunks + buildings against the frustum                       [P1]

GPU   compute pass (no render target)
        1. splat projection: Gaussian -> ProjectedSplat2D, frustum/alpha cull   [P2]
        2. sort visible splats by depth (vk_radix_sort)                         [P2]
        3. write DrawIndirectCommand (instanceCount = visible splats)           [P2]
      barrier: compute writes -> vertex/indirect reads

      graphics pass (dynamic rendering, color + depth)
        4. opaque:  terrain, buildings      depth test + write                  [P1]
        5. splats:  billboards, back to front, depth test, no depth write,
                    alpha blending over the meshes = compositing               [P3]
        6. overlay: ImGui, no depth, over everything
      present                                                                   [P4]
```

Splats are drawn after the meshes and test against their depth, so buildings hide splats behind
them, and splats in front blend over the buildings.

## Pipelines

| Pipeline | Owner | Stages | Input | Depth | Cull | Blend | Draw |
|---|---|---|---|---|---|---|---|
| terrain | P1 | vert, frag | vertex buffer (pos, normal, uv), albedo texture | test + write | back | off | indexed, per run of visible chunks of one LOD level |
| buildings | P1 | vert, geom, frag | vertex buffer (footprint triangles, base and roof height, color, wall mask) | test + write | back | off | non-indexed, per run of visible buildings |
| splat projection | P2 | compute | SSBO Gaussian -> SSBO ProjectedSplat2D | - | - | - | dispatch |
| splat sort | P2 | compute (vk_radix_sort) | SSBO keys/indices | - | - | - | dispatch |
| splat billboards | P3 | vert, frag | no vertex buffer: SSBO ProjectedSplat2D + sorted indices | test, no write | none | premultiplied alpha | indirect |

All pipelines read the camera from the same uniform buffer in descriptor set 0. Each owner keeps
their own buffers, textures and descriptor set 1.

## How features plug in (as built)

The feature set is fixed (map, splats, UI), so there is no plug-in interface. `Renderer`
(`src/Renderer.*`, app level) owns the frame resources (frame uniforms in set 0, the depth buffer,
the profiler) and every feature. `Renderer::draw()` is the whole frame, top to bottom: frame
uniforms from the camera, the barriers around the compute pass, begin rendering, then each
feature's record call in order (opaque, blended, overlay), each in a profiler scope.

The reusable pieces stay in `src/graphics/renderer/` and know no feature: `FrameUniformSets`,
`FrameProfiler` and the structs features are built and called with.

Each feature is a plain class with one method per phase it draws in; nothing is virtual.

```cpp
// graphics/renderer/Feature.hpp
struct FeatureSetup { RenderTargetFormats formats; uint32_t framesInFlight; vk::DescriptorSetLayout frameSetLayout; };
struct FeatureFrame { commandBuffer, frameIndex, extent, frameSet, FrameUniforms const& uniforms };

// Features (called by Renderer::draw())
class MapRenderer                                   // src/map/render/
{
public:
    MapRenderer(VulkanContext const&, FeatureSetup const&, MapScene const&, MapRendererConfig const&);
    void recordOpaque(FeatureFrame const&);
    void buildUi();                                 // LOD toggle, cull counts
};

class SplatRenderer                                 // src/splat/render/
{
public:
    SplatRenderer(VulkanContext const&, FeatureSetup const&, std::span<Gaussian const>);
    void recordCompute(FeatureFrame const&) const;  // project + sort (SplatComputePipeline)
    void recordBlended(FeatureFrame const&) const;  // billboards, indirect draw
    void buildUi() const;                           // gaussian count
};

class UiRenderer                                    // src/ui/render/
{
public:
    UiRenderer(VulkanContext const&, FeatureSetup const&, UiContext const&);
    void recordOverlay(FeatureFrame const&);
};
```

To add a feature: add it as a member of `Renderer` (after the frame resources), build it in the
constructor from `featureSetup`, call it at its place in `draw()` inside a profiler scope named
after it, and call its panel from `Renderer::buildUi()`.

A feature builds its pipelines from `FeatureSetup` (`Pipeline::graphics()` / `Pipeline::compute()`),
binds `frame.frameSet` as set 0 and keeps its own descriptor set 1. `Application` loads the scene
data (`loadMapScene()`, `loadSplatScene()`) and hands it to the `Renderer`, which passes it to the features.

### UI

The UI uses Dear ImGui (vcpkg port `imgui`, GLFW and Vulkan backends).

- `UiContext` (`src/ui/`) owns the ImGui context and GLFW input.
- `Application` calls `ui.beginFrame()` and `ui.endFrame()` each frame and passes `ui.wantsMouse()`
  to the camera, so clicks on UI windows don't turn it. It holds no widget code.
- In between, `buildStatsPanel()` (`src/ui/StatsPanel.*`) draws the Stats window, and
  `Renderer::buildUi()` draws the Renderer window with one section per feature (`buildUi()`).
- `UiRenderer` takes the `UiContext` in its constructor, so it can't be created before the ImGui
  context. It wraps ImGui's Vulkan backend, which keeps its own pipeline, descriptor pool and font texture.

ImGui stays out of the CPU libraries (`Assets`, `Map`, `Splat`) and the Vulkan framework (`Graphics`):
only the app and the features' render classes (`MapGpu`, `SplatGpu`, for their `buildUi()`) use it.

### Frame timings

`FrameProfiler` (`src/graphics/renderer/`, owned by the `Renderer`) times named scopes on the CPU
(recording, including culling) and on the GPU (timestamp queries):

```cpp
// in Renderer::draw()
{
    auto const scope = profiler.scope(featureFrame, "Map");  // ends when it goes out of scope
    map.recordOpaque(featureFrame);
}
```

- `Renderer::draw()` opens a "Frame" scope around the whole frame and one per feature call.
- Each frame in flight has its own query range. `Renderer::draw()` reads a slot's results right
  after `RenderContext::beginFrame()` has waited for that slot's fence, so reading never stalls.
  The results are `framesInFlight` frames old.
- Timings are averaged over 30 frames and shown in the Timings section of the Renderer window.
- GPU time per feature is approximate, because the GPU overlaps neighbouring work; the "Frame"
  time is accurate. If the graphics queue has no timestamps, only CPU times are shown.

Done in the framework: `FeatureSetup` / `FeatureFrame`, the frame with all four phases, `FrameProfiler`,
`GraphicsPipelineConfig` (depth, blend, cull, optional vertex input), compute pipelines, storage
buffers, the `geometryShader` device feature (used by the building pipeline), and the
`VK_KHR_push_descriptor` extension (used by vk_radix_sort).

Still open:

- `drawIndirectCount` (P1 GPU culling). Plain indirect draws are used by the splats.

## Open questions

1. Splats and meshes: do landmark splats need to write depth (e.g. for shadows), or is depth test only enough?
