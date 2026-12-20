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

```
VulkanRenderer [map] [--no-lod]
```

`map` is a name under `assets/maps` or a map directory (default: `sample`). `--no-lod` draws every
terrain chunk at full detail. Hold the right mouse button to look around, move with WASD, Q/E for down/up.

**Linux:** run `devenv shell`, then `build` and `run` (see `devenv.nix`).

## Repository layout

```
assets/       runtime data: shaders/ (common/, map/), maps/<name>/
src/          C++: platform/, scene/, assets/, graphics/{vulkan,gpu,renderer}/, map/
tests/        CPU checks (MapCheck)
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
  MapScene.hpp           entry point: loadMapScene() loads a map and builds the terrain and building meshes
  data/                  MapData (types), MapLoader (map.json -> MapData), MapSampling (height, uv)
  mesh/                  TerrainMeshData, TerrainLod, BuildingMeshData (geometry shader input), DrawRange,
                         BuildingExtrusion (CPU), MapMeshData (types), MeshConversion (-> MeshData)
  culling/               MapCulling (CPU frustum culling with scene/Frustum, merged draw ranges)
  export/                ObjExport (debug view in Blender)
  render/                MapRenderer, MapVertexLayout (the GPU part, compiled into the app)
```

Everything but `render/` is the CPU library `Map` (no Vulkan), which the app and MapCheck link.

```cpp
#include "map/MapScene.hpp"

MapScene const map = loadMapScene(AssetPaths::getMap("sample"));
// P3: map.data.foliageAreas, sampleTerrainHeight(map.data, xy)
// Plain meshes on demand: toMeshData(terrainToMapMesh(map.terrain)), extrudeBuildings(map.data, map.buildings)
```

`Application` loads the map at start (before the window opens), keeps the `MapScene` for scene
queries, places the camera above it and passes it to the `Renderer`. The `Renderer` owns a
`MapRenderer`, a feature: it is built from `FeatureSetup`, uploads what it draws and records it in
the opaque phase.

CPU-side types end in `Data` (`MapData`, `TerrainMeshData`, like `MeshData` and `ImageData`); the
plain names (`Mesh`, `Texture`, `Buffer`) are GPU objects in `graphics/gpu/`.

## Tests

`MapCheck` loads a map and checks the loader, the terrain mesh and the building mesh on the CPU
(no window or GPU):

```
ctest --test-dir build/windows-debug
build\windows-debug\bin\MapCheck.exe assets\maps\<name>
build\windows-debug\bin\MapCheck.exe assets\maps\<name> --obj out\map.obj
```

`--obj` also writes the terrain and the buildings (extruded on the CPU) as a Y-up OBJ with the
albedo texture, to look at a map in Blender, MeshLab or https://3dviewer.net before the renderer
draws it.

## P1: data pipeline and mesh engine

Task numbers come from the GitHub issue titles (GitHub issue number = task number + 4). The code
carries no task tags; the table below points from each task to its files.

| Task | Issue | What | Status |
|---|---|---|---|
| p1_001 | #5 | Map data format | Done (`docs/map-data-format.md`), Z-up |
| p1_002 | #6 | Sample map generator | Done (`tools/generate_sample_map.py`) |
| p1_003 | #7 | OSM export script | Done, tested on Munich's old town; DEM input not tested yet |
| p1_004 | #8 | One real map dataset | Area to be chosen with the team |
| p1_005 | #9 | Integrate with the framework | Done: `MapRenderer` hooked into the opaque phase (`src/map/render/`), map loaded by `Application` |
| p1_006 | #10 | Map loader | Done, checked by MapCheck |
| p1_007 | #11 | Terrain mesh | Done: drawn with the albedo and sun lighting |
| p1_008 | #12 | Building extrusion (geometry shader) | Done: drawn with the geometry shader; CPU extrusion (`src/map/mesh/BuildingExtrusion`) for the OBJ export |
| p1_009 | #13 | Backface + frustum culling (CPU) | Done: back faces culled by the pipelines, chunks and buildings by `MapCulling` each frame; checked by MapCheck |
| p1_010 to p1_013 | #14 to #17 | GPU culling, shadows, Hi-Z, mesh shaders | Not started; need framework support (see below) |
| p1_014 | #18 | Terrain LOD | Done: 4 levels per chunk with skirts against cracks (`src/map/mesh/TerrainLod`), chosen by distance, off with `--no-lod`; checked by MapCheck |

What the open tasks need from the framework (to agree with P4 first):

| Task | Needs |
|---|---|
| p1_010 GPU culling | A compute phase hook before the graphics pass (`Renderer::draw` has a TODO for it), device features `multiDrawIndirect` and `drawIndirectCount` |
| p1_011 Sun shadows | A phase before the main pass that renders depth into a feature's own shadow map |
| p1_012 Hi-Z occlusion culling | The depth buffer kept after the opaque pass (now `eDontCare`) and a compute phase after it, or last frame's depth |
| p1_013 Mesh shader extrusion | Device extension `VK_EXT_mesh_shader` with its features, and mesh pipelines in `Pipeline::graphics()` |
