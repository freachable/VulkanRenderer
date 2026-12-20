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
VulkanRenderer [map] [--no-lod] [--no-map] [--splat file] [--up axis] [--scale factor] [--trees file]... [--tree-density f]
```

`map` is a name under `assets/maps` or a map directory (default: `sample`). `--no-lod` draws every
terrain chunk at full detail.

Gaussian splats come from a binary 3DGS `.ply`: `--splat file`, or `assets/gaussians/scene.ply` if it
exists (`.ply` files are not in git). Without one, a synthetic cloud of 10,000 random splats is drawn
(the cone from the GPU self-test, scaled to a third of the map's size). `--up` is the file's up axis
(`-y` for COLMAP scenes, the default, `y` or `z`) and `--scale` scales it. The splat scene is placed
on the map: centered on the map's middle, standing on the terrain there. "Draw map" and "Draw splats" at
the top of the Renderer window show either or both (both by default). `--no-map` starts with the map
hidden and the camera pointed at the splats.

`--trees file` scatters copies of a Z-up tree or bush `.ply` (standing at the origin) over the map's
parks, woods and lawns; repeat it for several kinds of trees. `--tree-density` scales how many.

Checks: `ctest --test-dir build/windows-debug` runs `MapCheck` and `SplatCheck` (CPU only).
`VulkanRenderer --test-splat-compute` and `--test-splat-render` check the splat projection, sort and
billboards on the GPU, then exit. Hold the right mouse button to look around, move with WASD, Q/E for down/up.
The Stats window (ImGui) shows the frame rate and camera position. The Renderer window shows the CPU
and GPU time of the frame and of each feature, and has a section per feature (the Map section toggles
terrain LOD at runtime and shows how many chunks and buildings are visible; the Splats section shows the
gaussian count).

**Linux (NixOS):** run `devenv shell`, then `build` and `run` (see `devenv.nix`).