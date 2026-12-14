# Architecture

```text
editor (C++20, host)            tools/asset_cooker (C++20, host)
  document, panels, viewport  ->  project/scene JSON -> GAME.PAK
        |                                   |
        |          runtime/common (C99): validate PAK, world, update, draw
        |                 |                                |
   GlRenderer  <----------+                                +--> runtime/ps2 (PS2Build)
   (desktop preview)          P2eRenderer table                 GS / VIF / VU1 backend
```

The central decision: **the editor viewport renders cooked data through the same C runtime the
console runs.** Editing recooks in memory; scene loading, hierarchy, transforms, update and
draw order cannot diverge between desktop and PS2. Only the renderer backend differs.
Cost: every edit recooks (decoded assets are cached) and the preview can only show what the
cooked format can express, which is intended.

Related: [contracts](INTERFACE_CONTRACTS.md), [editor](EDITOR_ARCHITECTURE.md),
[assets](ASSET_PIPELINE.md), [gameplay](GAMEPLAY.md), [rendering](RENDERING_ARCHITECTURE.md), [build](BUILD_SYSTEM.md).

## Decisions

| Decision | Chosen | Alternatives and why not | Consequences |
|---|---|---|---|
| Editor UI | Dear ImGui (docking) + SDL3 | Qt: heavy, licensing and packaging cost. Web/Electron: not a native viewport. GLFW: no native file dialogs or process API | Small static binary, MIT/Zlib. Accessibility is weaker than native toolkits |
| Editor graphics | OpenGL 3.3 core | bgfx: second shader toolchain for a tiny feature set. Vulkan/Metal: far more code | Runs on Windows, Linux, macOS (deprecated there but supported). Isolated in `GlRenderer`, replaceable |
| Runtime language | C99 common code; PS2 side C/C++ as measured | C++ everywhere: toolchain and size risk without evidence of need | Compiles with MSVC, PS2Build GCC and LLVM (verified by T-002) |
| Scene model in runtime | Flat arrays per component, parents before children | Object per component: allocation and cache cost. Full ECS: no need yet | Fixed capacity, one arena, linear passes |
| Project format | JSON, sidecar `.meta` per asset | Binary project: not mergeable. Central asset table: merge conflicts | One file per scene |
| Cooked format | One PAK, offset based, validated once at load | Loose files: more seeks. Raw struct dumps with pointers: unsafe, not portable | Resident part plus one scene's group in EE RAM; long music is streamed |
| Preview equivalence | Cook then load | Separate editor renderer of the document: two code paths to keep equal | See above |
| PS2 framework | PS2Build SDK libraries, own backend | Fork Tyra/tyraX: PS2DEV toolchain, large coupled codebases. ps2gl: LGPL, GL emulation layer | More backend work; see [research](REFERENCE_RESEARCH.md) |
| Gameplay code | C99 scripts linked into the ELF; host library in the editor | Lua: measured 9x slower per object ([numbers](research/scripting.md)). Separate editor logic: would diverge | Play needs a second compiler (TinyCC, shipped with the editor); one ELF per set of scripts |
| Streaming unit | A whole scene's assets, loaded at the scene change | Background streaming inside a scene: needs placeholders, priorities and asynchronous reads that no sample game needs yet | A level change reads from the device; within a level nothing is loaded but music |
| Spatial partitioning | Cook-time clusters of 16 instances with boxes that grow at run time | Octree or grid updated every frame: more code and cost at these entity counts | Scattered movers make their cluster's box loose |
| Level of detail | Artist-made meshes switched by distance | Automatic simplification: quality is hard to guarantee | Artists supply the meshes |
| Spawning | Entities fixed per scene; pools of disabled ones | Run-time creation: needs allocation and fragmentation handling | Predictable memory; a level must declare its maximum |
| Prefabs | Copied into the scene by the editor | Run-time instancing: format and loader work with no memory gain yet | Zero run-time cost; instances update only in the open scene |
| Desktop build | CMake with pinned FetchContent | vcpkg/Conan: extra tool to install | First configure needs network |

## Not yet designed

Physics beyond character collision, streaming within a scene, skeletal animation, visual scripting, input action mapping.
