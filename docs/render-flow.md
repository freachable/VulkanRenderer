# Render flow and pipelines

> The frame flow is the plan for all features; "How features plug in" describes what is built today. Struct names for splats are from P2.

## One frame

```
CPU   update camera -> FrameUniforms (view, proj, cameraPos, viewport)          [P4]
      build the ImGui frame (UiContext::beginFrame/endFrame)
      cull terrain chunks + buildings against the frustum                       [P1]

GPU   compute pass (no render target)
        1. splat projection: Gaussian3D -> ProjectedSplat2D, frustum/alpha cull [P2]
        2. sort visible splats by depth (radix sort)                            [P2]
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
| splat projection | P2 | compute | SSBO Gaussian3D -> SSBO ProjectedSplat2D | - | - | - | dispatch |
| splat sort | P2 | compute | SSBO keys/indices | - | - | - | dispatch |
| splat billboards | P3 | vert, frag | no vertex buffer: SSBO ProjectedSplat2D + sorted indices | test, no write | none | premultiplied alpha | indirect |

All pipelines read the camera from the same uniform buffer in descriptor set 0. Each owner keeps
their own buffers, textures and descriptor set 1.

## How features plug in (as built)

The `Renderer` (`src/graphics/renderer/`) owns the frame: frame uniforms in set 0, the depth buffer,
the barriers around the compute pass and begin/end rendering. Each feature is a plain class the
`Renderer` owns and calls in its phase; there is no virtual interface.

```cpp
// graphics/renderer/Feature.hpp
struct FeatureSetup { RenderTargetFormats formats; uint32_t framesInFlight; vk::DescriptorSetLayout frameSetLayout; };
struct FeatureFrame { commandBuffer, frameIndex, extent, frameSet, FrameUniforms const& uniforms };

class MapRenderer                                   // src/map/render/
{
public:
    MapRenderer(VulkanContext const&, FeatureSetup const&, MapScene const&, MapRendererConfig const&);
    void recordOpaque(FeatureFrame const&);         // inside the graphics pass, depth write on
};

class UiRenderer                                    // src/ui/render/
{
public:
    UiRenderer(VulkanContext const&, FeatureSetup const&);
    void recordOverlay(FeatureFrame const&);        // last in the graphics pass, no depth
};
```

The UI uses Dear ImGui (vcpkg port `imgui`, GLFW and Vulkan backends). `UiContext` (`src/ui/`)
owns the ImGui context and GLFW input; `Application` is created with it before the `Renderer`,
builds the widgets between `ui.beginFrame()` and `ui.endFrame()` each frame, and passes
`ui.wantsMouse()` to the camera so clicks on UI windows don't turn it. `UiRenderer` wraps ImGui's
Vulkan backend, which keeps its own pipeline, descriptor pool and font texture. A feature that
wants a panel calls the ImGui API between those two calls.

A feature builds its pipelines from `FeatureSetup` (`Pipeline::graphics()` / `Pipeline::compute()`),
binds `frame.frameSet` as set 0 and keeps its own descriptor set 1. `Application` loads the scene
data (`loadMapScene()`) and hands it to the `Renderer`, which passes it to the features.

Done in the framework: `FeatureSetup` / `FeatureFrame`, the opaque and overlay phases, `GraphicsPipelineConfig`
(depth, blend, cull, optional vertex input), compute pipelines, storage buffers, and the
`geometryShader` device feature (used by the building pipeline).

Still open:

- The compute phase: `Renderer::draw()` has the barriers and a `TODO` where features' compute calls go.
- A blended phase after the opaque one (splat billboards, depth test without write).
- Indirect draws and `drawIndirectCount` (splats, P1 GPU culling).

## Open questions

1. Splats and meshes: do landmark splats need to write depth (e.g. for shadows), or is depth test only enough?
2. Compute and blended phase: one `recordCompute()` / `recordBlended()` per feature, called by the
   `Renderer` like `recordOpaque()`?
