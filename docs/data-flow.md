# Data flow (proposal)

> Sketch by P1: what data enters the project, who turns it into what, and what is handed to the next
> person, up to the final frame. Names marked *(planned)* do not exist yet and are proposals.
> Splat types are in `src/splat/SplatTypes.hpp` (mirrored in `assets/shaders/splat/splat_types.slang`).
> The per-frame GPU order is in [render-flow.md](render-flow.md); the map files are specified in
> [map-data-format.md](map-data-format.md).

## Overview

Read it like a UML activity diagram:

- **Rectangle**: a function or shader, with its owner (`P1: loadMapData()`).
- **Parallelogram**: data passed between two steps, with its format (type, fields, units).
- **Cylinder**: a file on disk or downloaded data, with its file format.
- **Dashed**: planned, not written yet.

```mermaid
flowchart TD
    subgraph SRC["1. Sources (downloaded)"]
        OSM[("OpenStreetMap via Overpass API<br/>vector polygons + lines, WGS84 lon/lat<br/>tags: height, building:levels, building:colour, highway")]
        DEM[("DEM GeoTIFF (Copernicus GLO-30 / SRTM)<br/>float32 raster, heights in m, own CRS")]
        GS[("3DGS scene .ply (binary)<br/>per Gaussian: x y z, scale_0..2 (log), rot_0..3,<br/>opacity (logit), f_dc_0..2 (SH0), f_rest (SH1-3)")]
    end

    subgraph OFF["2. Offline export (Python, P1)"]
        EXP["P1: osm_export.py<br/>(or generate_sample_map.py, no download)"]
    end

    subgraph DISK["Files on disk: assets/maps/&lt;name&gt;/ (format v1, docs/map-data-format.md)"]
        MJ[("map.json<br/>version 1, name, size [x, y] m,<br/>heightRange [min, max] m, file names")]
        HM[("heightmap.png<br/>gray 16-bit, 513 x 513, row 0 = north<br/>h = min + v / 65535 * (max - min)")]
        AL[("albedo.png<br/>RGB 8-bit sRGB, 2048 x 2048, row 0 = north")]
        BJ[("buildings.json<br/>footprint [[x, y], ...] m, triangles [i, ...],<br/>height m, color sRGB [0, 1]")]
        FJ[("foliage.json<br/>type (park, forest, ...), polygon [[x, y], ...] m")]
    end
    PLY[("assets/gaussians/scene.ply or --splat file<br/>same as the 3DGS scene")]

    subgraph CPU["3-5. Load and build (C++, CPU, once at start)"]
        SCENE["P1: loadMapScene() (map/MapScene.hpp)<br/>entry point, runs the P1 steps below in order"]
        LOAD["P1: loadMapData()"]
        MD[/"MapData<br/>size vec2 m, HeightField {width, height, float[] m},<br/>BuildingData[] {footprint vec2[], triangles u32[], height, color linear RGB},<br/>FoliageArea[] {type, polygon vec2[], bounds}, albedoPath"/]
        TER["P1: buildTerrainMesh()"]
        TM[/"TerrainMeshData<br/>TerrainVertex {position vec3, normal vec3, uv vec2}[],<br/>indices u32[], TerrainChunk {AABB, grid cells}[], chunkIndices DrawRange[]"/]
        BLD["P1: buildBuildingMesh()"]
        BM[/"BuildingMeshData (geometry shader input)<br/>BuildingVertex {footprint vec2, baseHeight, roofHeight, color vec3, wallMask}[],<br/>triangle list, BuildingDraw {vertices DrawRange, AABB}[]"/]
        EXT["P1: extrudeBuildings(), terrainToMapMesh()<br/>(CPU path, on demand: MapCheck, OBJ export)"]
        MM[/"MapMeshData<br/>MapMeshVertex {position, normal, color, uv}[], indices u32[]"/]
        OBJ["P1: writeMapObj()"]
        GPUM["P1: MapRenderer constructor<br/>buildTerrainLod(), Buffer, Texture (P4 classes)"]
        GR[/"GPU resources<br/>VkBuffer terrain vertices (+ skirts) + LOD indices,<br/>VkBuffer building vertices, VkImage albedo R8G8B8A8_SRGB"/]

        TREE[("tree templates (--trees *.ply)<br/>Z-up, standing at the origin")]
        FOL["P3: splat::placeFoliage() (splat/placement/FoliagePlacement.hpp)<br/>trees per m² by area type, spaced apart,<br/>on the terrain, turned around Z, scaled"]
        FP[/"Gaussian[] copies of the templates in world space"/]
        LSP["P3: splat::loadPly() (splat/io/PlyLoader.hpp)<br/>activations, up axis -> Z-up, scale"]
        G3[/"Gaussian[] (256 B each, std430)<br/>center vec3 (world Z-up), rotation vec4 (unit quaternion),<br/>scale vec3 (exp), opacity (sigmoid), f_dc vec3 (SH0), f_rest float[45] (SH1-3)"/]
        UPL["P2: SplatComputePipeline (upload)"]
    end

    subgraph FRAME["6. Every frame"]
        CAM["P4: Camera"]
        FU[/"FrameUniforms (UBO, set 0, 240 B, common/frame.slang)<br/>view, proj, viewProj mat4, cameraPos vec4,<br/>viewport vec4 (width, height, focal x, focal y), sunDirection vec4"/]
        CULL["P1: frustum culling (CPU, culling/MapCulling.hpp)"]
        VIS[/"visible draws<br/>TerrainChunk / BuildingDraw ranges"/]
        PROJ["P2: project.slang (compute)"]
        PS[/"ProjectedSplat2D[] SSBO (64 B each)<br/>ndcCenterDepth, axes (3-sigma), conicOpacity, color<br/>+ DrawIndirectCommand {6, visible count, 0, 0}<br/>+ depth keys u32[]"/]
        SORT["P2: vk_radix_sort (compute, library)"]
        SI[/"sorted indices u32[] SSBO, back to front"/]
        MESH["P1: MapRenderer::recordOpaque()<br/>terrain.slang, building.slang"]
        CD[/"color B8G8R8A8_SRGB + depth D32_SFLOAT"/]
        BB["P3: splat/render.slang (SplatRenderer::recordBlended)"]
        PRES["P4: Renderer, present"]
    end

    OUT(["Final frame in the window"])

    OSM --> EXP
    DEM --> EXP
    EXP --> MJ & HM & AL & BJ & FJ
    GS --> PLY

    SCENE -.-> LOAD
    MJ & HM & AL & BJ & FJ --> LOAD
    LOAD --> MD
    MD --> TER --> TM
    MD --> BLD --> BM
    BM --> EXT --> MM --> OBJ
    TM --> GPUM
    BM --> GPUM
    MD -->|"albedoPath"| GPUM
    GPUM --> GR

    MD -->|"foliageAreas, heights"| FOL --> FP
    TREE --> FOL
    PLY --> LSP
    LSP --> G3
    FP -->|"appended"| G3
    G3 --> UPL

    CAM --> FU
    FU --> CULL
    TM -.->|"chunk AABBs"| CULL
    BM -.->|"building AABBs"| CULL
    CULL --> VIS --> MESH
    GR --> MESH
    FU --> MESH
    UPL -->|"SSBO Gaussian"| PROJ
    FU --> PROJ
    PROJ --> PS
    PS -->|"depth keys"| SORT --> SI
    PS --> BB
    SI --> BB
    MESH --> CD --> BB
    BB -->|"color, alpha blended"| PRES
    PRES --> OUT

    classDef data fill:#eef4ff,stroke:#5b7bb5,color:#000
    classDef planned stroke-dasharray: 5 5
    class MD,TM,BM,MM,GR,FP,G3,FU,VIS,PS,SI,CD data
```

## Intermediate data formats

| Data | Kind | Format | Made by | Read by |
|---|---|---|---|---|
| OSM features | Download | Vector polygons / lines, WGS84, OSM tags | Overpass API | P1 `osm_export.py` |
| DEM | Download | GeoTIFF, float32 heights in m | Copernicus / SRTM | P1 `osm_export.py` |
| `map.json` | File | JSON: `version` 1, `name`, `size` [x, y] m, `heightRange` [min, max] m, file names | P1 export | P1 `loadMapData()` |
| `heightmap.png` | File | 16-bit grayscale PNG, 513 x 513, row 0 = north, `h = min + v / 65535 * (max - min)` | P1 export | P1 `loadMapData()` |
| `albedo.png` | File | 8-bit RGB PNG, sRGB, 2048 x 2048, row 0 = north | P1 export | P4 `Texture` |
| `buildings.json` | File | JSON: `footprint` [[x, y], ...] m, `triangles` [i, ...], `height` m, `color` sRGB | P1 export | P1 `loadMapData()` |
| `foliage.json` | File | JSON: `type`, `polygon` [[x, y], ...] m | P1 export | P1 `loadMapData()`, then P3 |
| `.ply` | File | Binary PLY, standard 3DGS attributes (log scale, logit opacity, SH) | 3DGS training | P3 `splat::loadPly()` |
| `MapData` | C++ struct | `size`, `HeightField` (float m, row-major), `BuildingData[]`, `FoliageArea[]`, `albedoPath` | P1 `loadMapData()` | P1, P3, P4 |
| `TerrainMeshData` | C++ struct | `TerrainVertex{position, normal, uv}`, u32 indices, chunks with AABB | P1 `buildTerrainMesh()` | P1 |
| `BuildingMeshData` | C++ struct | `BuildingVertex{footprint, baseHeight, roofHeight, color, wallMask}` triangle list, one `BuildingDraw` per building | P1 `buildBuildingMesh()` | P1 (geometry shader, CPU extrusion) |
| `MapMeshData` | C++ struct | `MapMeshVertex{position, normal, color, uv}`, u32 indices | P1 `extrudeBuildings()` | P1 `toMeshData()`, `writeMapObj()` |
| `MeshData` | C++ struct (P4) | `Vertex{pos, color, texCoord}`, u32 indices | P1 `toMeshData()`, on demand | P4 `Mesh` (not used for the map now) |
| `Gaussian[]` | C++ / SSBO | 256 B: `center`, `rotation`, `scale`, `opacity`, `f_dc` (SH0), `f_rest[45]` (SH1-3) | P3 `splat::loadPly()` | P2 |
| `FrameUniforms` | UBO, set 0 | `view`, `proj`, `viewProj`, `cameraPos`, `viewport`, `sunDirection` (`common/frame.slang`) | P4 `Renderer` + `Camera` | P1, P2, P3 |
| `ProjectedSplat2D[]` | SSBO | 4 x vec4, 64 B: `ndcCenterDepth`, `axes`, `conicOpacity`, `color` | P2 `project.slang` | P3 |
| `DrawIndirectCommand` | Buffer | `VkDrawIndirectCommand`: 6 vertices, visible splats as instances | P2 `project.slang` | P3 (indirect draw) |
| Sorted indices | SSBO | u32[], back to front | P2 vk_radix_sort | P3 |
| Color + depth | Images | `B8G8R8A8_SRGB` swapchain, `D32_SFLOAT` depth | P1 opaque pass | P3 (depth test), P4 present |

## Stage 1: sources

| Data | From | Format | Used for |
|---|---|---|---|
| Buildings, green areas, water, roads | OpenStreetMap via the Overpass API (`osmnx`) | Vector polygons / lines, WGS84 lon/lat, OSM tags (`height`, `building:levels`, `building:colour`) | Building footprints + heights, foliage areas, albedo |
| Terrain elevation | Copernicus GLO-30 or SRTM, e.g. from OpenTopography | GeoTIFF raster, meters | Heightmap (optional; flat without it) |
| Landmarks, foliage splats | 3DGS scenes, trained by us or public datasets *(to decide, P3)* | `.ply` with position, scale, rotation, opacity, SH colors | Splats |

## Stage 2: offline export (P1, Python)

| Step | Function (`tools/`) | Input | Output |
|---|---|---|---|
| Download | `osm_export.features()`, `ox.graph_from_bbox()`, `with_retries()` | `--bbox W S E N` | GeoDataFrames (WGS84) |
| Local frame | `ox.projection.project_gdf()`, `to_local()` | WGS84 | UTM meters, centered on the bbox: x east, y north |
| Buildings | `parse_height()`, `parse_color()`, `mapformat.make_building()` (`clean_polygon`, `triangulate`) | OSM polygons + tags | Footprint (CCW), triangles, height, color |
| Foliage | `mapformat.make_foliage_area()` | Parks, forests, grass | Polygon + kind |
| Albedo | PIL `ImageDraw` | Green, water, roads, buildings | `albedo.png`, row 0 = north |
| Heightmap | `rasterio.warp.reproject()`, `mapformat.write_heightmap_png()` | DEM GeoTIFF | `heightmap.png`, 16-bit, with `heightRange` |
| Write | `mapformat.write_map()` | All of the above | `map.json`, `buildings.json`, `foliage.json` |

`generate_sample_map.py` writes the same files from a synthetic city, without downloads.

**Hand-over:** the folder `assets/maps/<name>/` (format version 1). Readers: P1 (terrain, buildings),
P3 (`foliage.json` to place foliage splats), P4 (`map.size` for the camera range).

## Stage 3: load and build on the CPU (P1, C++)

Teammates call one function, `loadMapScene()` in `src/map/MapScene.hpp`. It loads the map, builds the
terrain and building meshes and returns `MapScene { data, terrain, buildings }`. `Application` calls it
once at start (the map is the first command-line argument), keeps the `MapScene` for scene queries and
passes it to the `Renderer`, whose `MapRenderer` uploads what it draws. The CPU-extruded meshes and
`MeshData` are built only on demand.

| Function (`src/map/`) | Input | Output | Notes |
|---|---|---|---|
| `loadMapScene()` (`MapScene.hpp`) | Map folder | `MapScene`: `MapData`, `TerrainMeshData`, `BuildingMeshData` | Entry point for P3 and P4 |
| `loadMapData()` (`data/MapLoader.hpp`) | Map folder | `MapData` (size, `HeightField`, buildings, foliage, albedo path) | Rejects other format versions |
| `mapWorldToUv()`, `sampleTerrainHeight()` (`data/MapSampling.hpp`) | `MapData`, world xy | uv, height | Shared helpers |
| `buildTerrainMesh()` (`mesh/TerrainMeshData.hpp`) | `MapData` | `TerrainMeshData`: vertices (pos, normal, uv), indices, chunks with bounds | Grid up to 513², 32-cell chunks for culling |
| `buildTerrainLod()` (`mesh/TerrainLod.hpp`) | `TerrainMeshData` | `TerrainLod`: index ranges per chunk for 4 levels, skirt vertices | Used by `MapRenderer`; level chosen per chunk by distance (p1_014) |
| `buildBuildingMesh()` (`mesh/BuildingMeshData.hpp`) | `MapData` | `BuildingMeshData`: footprint triangles + heights + wall mask, one draw per building | Input of the geometry shader |
| `extrudeBuildings()` (`mesh/BuildingExtrusion.hpp`) | `BuildingMeshData` | `MapMeshData`: roofs + walls as triangles | CPU path, same rules as the geometry shader |
| `terrainToMapMesh()`, `toMeshData()` (`mesh/MeshConversion.hpp`) | `MapMeshData` | P4's `MeshData` (`Vertex{pos, color, texCoord}`, uint32 indices) | On demand, for P4's `Mesh` |
| `writeMapObj()` (`export/ObjExport.hpp`) | `MapMeshData` | `.obj` + `.mtl` + albedo | Debug view in Blender / 3dviewer.net |

## Stage 4: splats on the CPU (P3, then P2)

| Function | Owner | Input | Output |
|---|---|---|---|
| `splat::loadPly()` (`splat/io/PlyLoader.hpp`, `Splat` library) | P3 | `.ply`, up axis (`-y`, `y`, `z`), scale | `LoadedSplatCloud`: `std::vector<Gaussian>` (world, Z-up; opacity after sigmoid, scale after exp, unit quaternion, SH rotated with the up axis) and bounds |
| `splat::placeFoliage()` (`splat/placement/FoliagePlacement.hpp`, `Splat` library) | P3 | `MapData` foliage areas and heights, tree templates (`--trees`) | Copies of the templates in world space, appended to the splats. A copy per tree, no instancing yet |
| Landmark placement *(planned)* | P3 | Splat scene + placement (`landmarks.json`?) | Gaussians in world space |
| Upload | P2 | `Gaussian[]` (`RendererScene::splats`) | `SplatComputePipeline::inputGaussians` (SSBO, set 1 binding 0); `Application` frees the CPU copy afterwards |

## Stage 5: GPU resources (P4 framework)

| Class | Input | Output |
|---|---|---|
| `MapRenderer` (P1, uses P4's `Buffer`, `Texture`) | `MapScene` | Terrain vertex + LOD index buffers, building vertex buffer, albedo texture |
| `Mesh` | `MeshData` | Vertex + index buffer |
| `Camera`, `Renderer` | Window input | `FrameUniforms`: view, proj, viewProj, cameraPos, viewport, sunDirection (set 0) |

## Stage 6: every frame

| Step | Owner | Shader / function | Input | Output |
|---|---|---|---|---|
| Frustum culling | P1 | `culling/MapCulling.hpp` (CPU) | Chunk / building bounds, view-proj | Visible draws |
| Splat projection | P2 | `splat/project.slang` (compute) | `Gaussian` SSBO, `FrameUniforms` | `ProjectedSplat2D` SSBO (NDC center + depth, axes, conic + opacity, color), `DrawIndirectCommand` |
| Sort | P2 | vk_radix_sort (compute, FetchContent) | View-space depth keys | Sorted indices (back to front) |
| Terrain | P1 | `map/terrain.slang` | Terrain buffers, albedo | Color + depth |
| Buildings | P1 | `map/building.slang` (vert, geom, frag) | Building buffers | Color + depth |
| Splat billboards | P3 | `splat/render.slang` | `ProjectedSplat2D`, sorted indices, indirect args, depth buffer | Color, alpha-blended over the meshes |
| Present | P4 | `Renderer` | Swapchain image | **Final frame in the window** |

## Open points

1. Where the splat `.ply` files come from (own training or public scenes) and who converts them (P3?).
2. Landmark placement: a `landmarks.json` in the map folder (see map-data-format.md, open question 1)?
3. Splat orientation: done for whole scenes with `--up` (`splat::UpAxis`); a whole scene is placed on the terrain at the map's center (`Application`). Placing several scenes at chosen spots (`landmarks.json`?) is still open.
