# VulkanRenderer

3D maps rendered with meshes and 3D Gaussian splats combined, in Vulkan, C++20 and Slang.
Team project for the TUM GPU-Pro lab (WiSe 2026/27).

## Build

Dependencies come from vcpkg (`vcpkg.json`) and are built on the first configure. Shaders are
compiled with `slangc` during the build.

**Windows:** Visual Studio 2022 or 2026 with the "Desktop development with C++" workload
(it includes CMake, Ninja and vcpkg). In an "x64 Native Tools Command Prompt":

```
set VCPKG_ROOT=C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg
cmake --preset windows-debug
cmake --build --preset windows-debug
build\windows-debug\bin\VulkanRenderer.exe
```

`VCPKG_ROOT` is the vcpkg that comes with Visual Studio (adjust the path for VS 2022), or your own clone.

With a non-English Visual Studio, run `chcp 65001` in the prompt first. Otherwise Ninja does not
understand the compiler's localized include notes, and editing a header does not rebuild the files
that include it.

The app draws the map `assets/maps/sample`; set `VR_MAP=<name>` to draw `assets/maps/<name>` instead.
Hold the right mouse button to look around, move with WASD, Q/E for down/up. `VR_LOD=0` turns the
terrain level of detail off, to compare the triangle counts printed in the console. Culling runs on the
GPU; `VR_CULL=cpu` switches to the CPU version, and `VR_TIMING=1` prints CPU and GPU times every second.

**Linux:** run `devenv shell`, then `build` and `run` (see `devenv.nix`).

## Repository layout

```
assets/       runtime data: shaders/, textures/, meshes/, maps/<name>/
src/          C++: platform/, scene/, assets/, graphics/{vulkan,gpu,renderer}/, map/
tests/        checks: MapCheck (CPU), GpuCullCheck (needs a GPU)
tools/        offline Python scripts that produce map data
docs/         map-data-format.md, render-flow.md (frame flow), data-flow.md (data from sources to frame)
```

## World space

Z-up and right-handed: **x east, y north, z up**, in meters (ENU, as in GIS). The camera and the
map data both use it; splat data needs a transform into it.

## Map data

Maps live in `assets/maps/<name>/`. The format is described in [docs/map-data-format.md](docs/map-data-format.md).

```
python tools/generate_sample_map.py          # synthetic map, writes assets/maps/sample

pip install -r tools/requirements.txt        # real map from OpenStreetMap
python tools/osm_export.py --bbox W S E N --out assets/maps/<name> [--dem dem.tif]
```

`--bbox` is west south east north in degrees. Without `--dem` the terrain is flat. The public
Overpass server is sometimes busy; the script retries. If it stays unreachable, use a mirror with
`--overpass-url https://maps.mail.ru/osm/tools/overpass/api`. When a download fails, the script stops
before it writes anything, so an earlier export stays as it was.

## Using a map in code

P1's map module is in `src/map/`, one file per step, in the order of [docs/data-flow.md](docs/data-flow.md):

```
src/map/
  MapScene.hpp           entry point: loadMapScene() loads a map and builds all meshes
  data/                  MapData (types), MapLoader (map.json -> MapData), MapSampling (height, uv)
  mesh/                  TerrainMesh, TerrainLod, BuildingMesh (geometry shader input), BuildingExtrusion (CPU),
                         MapMesh (types), MeshConversion (-> P4's MeshData)
  culling/               Frustum, MapCulling (CPU frustum culling, merged draw ranges),
                         GpuCulling (compute shader, indirect draws), ReadbackBuffer (GPU results on the CPU)
  render/                MapRenderer (culls in the compute phase, draws in the opaque phase),
                         GpuTimer (timestamp queries)
  export/                ObjExport (debug view in Blender; only linked into MapCheck)
```

```cpp
#include "map/MapScene.hpp"

MapScene const map = loadMapScene(assetDir / "maps" / "sample");
Mesh    terrain(context, map.terrainMeshData);               // P4's Mesh
Mesh    buildings(context, map.buildingMeshData);
Texture albedo(context, loadImage(map.data.albedoPath));     // P4's Texture
// P3: map.data.foliageAreas, sampleTerrainHeight(map.data, xy)
```

The renderer already draws the map: `Renderer` owns a `MapRenderer` (like `DemoMeshRenderer`) and
calls `map.recordCompute()` in the compute phase and `map.recordOpaque()` in the opaque phase.

## Tests

`MapCheck` loads a map and checks the loader, the terrain mesh and the building mesh on the CPU
(no window or GPU):

```
ctest --test-dir build/windows-debug
build\windows-debug\bin\MapCheck.exe assets\maps\<name>
build\windows-debug\bin\MapCheck.exe assets\maps\<name> --obj out\map.obj
```

`GpuCullCheck [map directory]` runs the culling shader for 204 fixed cameras and compares every indirect draw
with the CPU culling. It needs a GPU but shows no window; in debug builds a validation message fails it.

`MapCheck --obj` also writes the terrain and the buildings (extruded on the CPU) as a Y-up OBJ with the
albedo texture, to look at a map in Blender, MeshLab or https://3dviewer.net before the renderer
draws it.

## P1: data pipeline and mesh engine

P1 code is tagged with comments such as `p1_001`: the number is the P1 task number from the
GitHub issue title (GitHub issue number = task number + 4). The first tag in a file also names
the GitHub issue, e.g. `p1_001 (GitHub #5)`.

| Task | Issue | What | Status |
|---|---|---|---|
| p1_001 | #5 | Map data format | Done (`docs/map-data-format.md`), Z-up |
| p1_002 | #6 | Sample map generator | Done (`tools/generate_sample_map.py`) |
| p1_003 | #7 | OSM export script | Done, tested on Munich's old town; DEM input not tested yet |
| p1_004 | #8 | One real map dataset | Area to be chosen with the team |
| p1_005 | #9 | Integrate with the framework | Done: `MapRenderer` hooked into the opaque phase (`src/map/render/`) |
| p1_006 | #10 | Map loader | Done, checked by MapCheck |
| p1_007 | #11 | Terrain mesh | Done: drawn with the albedo and sun lighting |
| p1_008 | #12 | Building extrusion (geometry shader) | Done: drawn with the geometry shader; CPU extrusion (`src/map/mesh/BuildingExtrusion`) for the OBJ export |
| p1_009 | #13 | Backface + frustum culling (CPU) | Done: back faces culled by the pipelines, chunks and buildings by `MapCulling` each frame, stats printed; checked by MapCheck |
| p1_010 | #14 | GPU-driven frustum culling | Done: `GpuCulling` (`mesh/cull.slang`) culls, picks the LOD level and writes indirect draws; checked by GpuCullCheck; timings below |
| p1_011 to p1_013 | #15 to #17 | Shadows, Hi-Z, mesh shaders | Not started; need framework support (see below) |
| p1_014 | #18 | Terrain LOD | Done: 4 levels per chunk with skirts against cracks (`src/map/mesh/TerrainLod`), chosen by distance; checked by MapCheck |

p1_010 timings: CPU culling (`VR_CULL=cpu`) against GPU culling, `VR_TIMING=1`, release build, RTX 5070 Ti,
1280 x 720, start camera. Mean of three runs, in microseconds per frame. CPU = culling and recording the draws.

| Map | Buildings | Culling | CPU | GPU cull | GPU draw |
|---|---|---|---|---|---|
| sample | 289 | CPU | 8 | - | 27 |
| | | GPU | 10 | 17 | 15 |
| Munich old town | 658 | CPU | 18 | - | 39 |
| | | GPU | 9 | 17 | 21 |
| Munich repeated 5 x 5 | 16450 | CPU | 180 | - | 80 |
| | | GPU | 12 | 18 | 69 |

The CPU time stays nearly constant with GPU culling, so it pays off on large maps; on the sample map it does
not. The GPU time (cull + draw) is about the same in both modes. The GPU appends its draws in any order, so
where two buildings share an edge at exactly the same depth, single pixels can differ from frame to frame.

What the open tasks need from the framework (to agree with P4 first):

| Task | Needs |
|---|---|
| p1_011 Sun shadows | A phase before the main pass that renders depth into a feature's own shadow map |
| p1_012 Hi-Z occlusion culling | The depth buffer kept after the opaque pass (now `eDontCare`) and a compute phase after it, or last frame's depth |
| p1_013 Mesh shader extrusion | Device extension `VK_EXT_mesh_shader` with its features, and mesh pipelines in `Pipeline::graphics()` |
