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

The app draws the map `assets/maps/sample`; set `VR_MAP=<name>` to draw `assets/maps/<name>` instead.
Hold the right mouse button to look around, move with WASD, Q/E for down/up.

**Linux:** run `devenv shell`, then `build` and `run` (see `devenv.nix`).

## Repository layout

```
assets/       runtime data: shaders/, textures/, meshes/, maps/<name>/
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
Overpass server is sometimes busy; the script retries.

## Using a map in code

P1's map module is in `src/map/`, one file per step, in the order of [docs/data-flow.md](docs/data-flow.md):

```
src/map/
  MapScene.hpp           entry point: loadMapScene() loads a map and builds all meshes
  data/                  MapData (types), MapLoader (map.json -> MapData), MapSampling (height, uv)
  mesh/                  TerrainMesh, BuildingMesh (geometry shader input), BuildingExtrusion (CPU),
                         MapMesh (types), MeshConversion (-> P4's MeshData)
  culling/               Frustum, MapCulling (CPU frustum culling, merged draw ranges)
  render/                MapRenderer (draws the map in the renderer's opaque phase)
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
calls `map.recordOpaque()` in the opaque phase.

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
| p1_010 to p1_014 | #14 to #18 | GPU culling, shadows, Hi-Z, mesh shaders, terrain LOD | Not started |
