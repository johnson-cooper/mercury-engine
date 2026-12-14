# MASTER DEVELOPMENT PROMPT — PS2-NATIVE CROSS-PLATFORM GAME ENGINE

## 1. Role and project objective

Act as a principal game engine architect, senior C/C++ developer, PlayStation 2 hardware specialist, graphics programmer, developer tooling engineer, UI/UX designer, and performance optimization specialist.

We are developing a new, professional, open-source game engine specifically designed for creating native PlayStation 2 games.

The project must use PS2Build as its foundational PlayStation 2 SDK, compiler integration, dependency manager, and build system.

https://ps2build.dev/

The engine must include a fully functional graphical desktop editor that runs on Windows 10 and 11, macOS (including Apple Silicon and Intel where supported), and Linux.

The engine must support:

- Native 2D PlayStation 2 games.
- Native 3D PlayStation 2 games.
- Hybrid 2D/3D games.
- Visual scene creation.
- Asset importing and management.
- Gameplay programming.
- Desktop gameplay testing.
- Integrated PCSX2 testing.
- Exporting executable games for physical PlayStation 2 consoles.
- Hardware-aware performance profiling.
- Memory-budget validation.
- A straightforward workflow suitable for developers without extensive PlayStation 2 programming experience.

The long-term goal is to create an experience comparable in accessibility to Godot, Unity, or GameMaker, but specifically engineered around the actual capabilities and limitations of the PlayStation 2.

This is not a modern PC engine with a PS2 exporter added afterward. This is a native PS2 engine with a modern desktop development environment built around it.

The engine must prioritize real PlayStation 2 hardware over emulator-only functionality.

Do not simply generate a proposal. Research, architect, implement, compile, test, document, and progressively develop the project.

## 2. Non-negotiable development principles

1. Physical PlayStation 2 hardware compatibility is mandatory.
2. PS2Build must remain the foundational PS2 build system.
3. Windows, macOS, and Linux must be first-class editor platforms.
4. The engine must support both 2D and 3D development.
5. The desktop editor must remain completely separate from the PS2 runtime.
6. Runtime memory consumption must be aggressively controlled.
7. Performance must be predictable, measurable, and stable.
8. Assets must be converted offline into efficient PS2-native formats.
9. Developers must receive warnings before exceeding hardware budgets.
10. The engine must not rely on emulator-specific behavior or increased emulator memory.
11. The engine must be usable entirely offline after its dependencies have been installed.
12. A game should be exportable through the GUI without requiring manual command-line interaction.
13. Avoid unnecessary dependencies, abstraction layers, and runtime complexity.
14. Maintainability, documentation, and reproducible builds are mandatory.
15. Never sacrifice hardware stability to implement a superficial feature.
16. Never present an unimplemented feature as functional.
17. Never fabricate benchmark results or claim physical hardware validation when only emulator testing was performed.
18. Do not introduce unnecessary cloud services, accounts, telemetry, or external APIs.

The runtime must be capable of producing legitimate standalone homebrew software. Do not include copyrighted BIOS files, commercial game assets, proprietary Sony SDK components, or unauthorized intellectual property.

## 3. Mandatory research phase

Before making substantial architectural decisions, conduct a detailed research phase. Use internet research, GitHub repository inspection, local source analysis, available MCP servers, existing documentation, and actual source code. Do not rely exclusively on README descriptions.

Investigate implementation details, architecture, limitations, dependencies, licensing, performance characteristics, and hardware compatibility.

### 3.1 PS2Build

Primary documentation:

- https://ps2build.dev/
- https://ps2build.dev/llms.txt
- https://ps2build.dev/llms-full.txt
- https://api.ps2build.dev/

Read the available documentation concerning SDK installation; Windows, macOS, and Linux support; ps2.yaml project definitions; available and custom packages; dependency management; compiler selection; LLVM and GCC toolchains; EE optimization; IOP compilation; Vector Unit compilation; VCL; Graphics Synthesizer programming; DMA; EE, IOP, and SIF communication; audio; storage; controllers; and MCP integration.

Determine the correct way to generate and maintain PS2Build projects programmatically. Inspect the locally installed PS2Build version, if available. Use documented commands and APIs. Do not invent unsupported PS2Build functionality. Do not create a competing PS2 SDK or replace PS2Build with a manually maintained cross-compilation environment.

### 3.2 Native PS2 game engines

- Tyra: https://github.com/h4570/tyra
- tyraX: https://github.com/doctorspider42/tyraX
- R2Engine: https://github.com/Rider-UwU-Black/R2Engine
- Rebax: https://github.com/PS2HomeDeveloper/Rebax
- ps2-forge: https://github.com/Ijtihed/ps2-forge
- PS2-Engine: https://github.com/nicholas477/PS2-Engine

Determine which repositories are available, functional, maintained, and appropriate for reference. Treat all supplied feature descriptions as unverified until confirmed through source code or documentation.

Study VU1 rendering pipelines, VU0 mathematics, DMA packet construction, vertex transformations, geometry clipping, texture management, Graphics Synthesizer state management, memory allocation, scene representation, asset serialization, animation, audio, input, file systems, desktop editor integration, emulator testing, and export pipelines.

Tyra and tyraX should receive particularly detailed investigation regarding their native PS2 rendering implementations. R2Engine and Rebax should receive particular attention regarding editor-to-console workflows.

Determine whether any existing PS2 rendering implementation is sufficiently modular, efficient, legally compatible, and maintainable to reuse. Do not automatically fork an entire existing engine. Select the best technical solutions based on evidence.

### 3.3 Low-level SDK and hardware references

- https://github.com/ps2dev/ps2sdk
- https://github.com/ps2dev/gsKit
- https://github.com/ps2dev/ps2gl
- https://github.com/ButterscotchRunner/Butterscotch
- https://psi-rockin.github.io/ps2tek/

Research trustworthy technical documentation covering Emotion Engine architecture, R5900 instruction set, Graphics Synthesizer, VU0 and VU1, VIF0 and VIF1, GIF, DMA controller, scratchpad RAM, SPU2, IOP, SIF, cache behavior, GS texture formats, GS framebuffer and depth-buffer allocation, memory alignment, DMA synchronization, interrupts, video modes, NTSC and PAL timing, USB, HDD, memory card, MMCE, network, and optical storage. Record relevant architectural facts and their sources.

### 3.4 Modern engine and editor references

Study these projects for architectural inspiration, editor UX, scene management, scripting, asset pipelines, and developer workflows:

- Godot: https://github.com/godotengine/godot
- Blender: https://github.com/blender/blender
- UPBGE: https://github.com/UPBGE/upbge
- O3DE: https://github.com/o3de/o3de
- Wicked Engine: https://github.com/turanszkij/WickedEngine
- Flax Engine: https://github.com/FlaxEngine/FlaxEngine
- Defold: https://github.com/defold/defold
- Urho3D: https://github.com/urho3d/Urho3D
- Panda3D: https://github.com/panda3d/panda3d
- Cocos2d-x: https://github.com/cocos2d/cocos2d-x
- Torque3D: https://github.com/TorqueGameEngines/Torque3D
- ezEngine: https://github.com/ezEngine/ezEngine

Study these rendering frameworks:

- raylib: https://github.com/raysan5/raylib
- OGRE Next: https://github.com/OGRECave/ogre-next
- bgfx: https://github.com/bkaradzic/bgfx
- Diligent Engine: https://github.com/DiligentGraphics/DiligentEngine
- The Forge: https://github.com/ConfettiFX/The-Forge

Modern game engines should primarily influence the desktop development environment and architecture. Do not attempt to port an entire modern AAA engine to the PS2. Do not introduce modern graphics abstractions that fundamentally conflict with GS and VU architecture. The editor should feel modern, but the actual runtime must remain appropriate for sixth-generation console hardware.

### 3.5 Existing Casket Labs and Cooper Johnson PS2 projects

Perform a detailed source-code investigation of these existing projects:

- https://github.com/johnson-cooper/GEN1PS2
- https://github.com/johnson-cooper/2004sp-ps2port
- https://github.com/johnson-cooper/vril-engine
- https://github.com/johnson-cooper/cod4ps2
- https://github.com/johnson-cooper/ssb-decomp-re

Investigate their PS2Build configurations, rendering pipelines, VU microprograms, memory management, hardware-specific optimizations, texture conversion, audio systems, storage drivers, controller handling, frame pacing, asset streaming, crash detection, hardware compatibility fixes, build scripts, emulator testing workflows, runtime profiling, and modding interfaces.

Read commit history and technical documentation where useful. Investigate both successful optimizations and changes that were reverted because they caused instability or reduced performance.

**GEN1PS2:** 2D rendering, tile-based rendering, sprite management, input and menus, modding architecture, asset packaging.

**2004sp-ps2port:** Large-world rendering, visibility management, object residency, memory pressure, audio conversion and playback, storage compatibility, hardware performance optimizations, DMA and GS offloading.

**vril-engine:** FPS-oriented rendering, texture management, first-person movement, storage compatibility, hardware stability.

**cod4ps2:** Complex 3D environments, visibility systems, scene geometry, texture residency, frame-time optimization, high-density rendering, hardware performance bottlenecks, maintaining visual quality under hardware constraints.

**ssb-decomp-re:** Animation, controller input, multiplayer-oriented gameplay, asset conversion, runtime packaging, PS2 graphics adaptation.

These are investigation targets, not assumptions that every listed capability is already implemented. Treat every reference repository as read-only. Do not edit, push, create commits, open pull requests, or alter any reference repository. All development must occur inside the new engine project.

## 4. Architecture research deliverables

Create the following documentation before committing to major dependencies:

- docs/ARCHITECTURE.md
- docs/REFERENCE_RESEARCH.md
- docs/PS2_HARDWARE.md
- docs/MEMORY_BUDGETS.md
- docs/RENDERING_ARCHITECTURE.md
- docs/ASSET_PIPELINE.md
- docs/BUILD_SYSTEM.md
- docs/EDITOR_ARCHITECTURE.md
- docs/LICENSING.md
- docs/ROADMAP.md
- docs/TESTING.md
- docs/HARDWARE_VALIDATION.md

For each architectural decision, document alternatives considered, advantages, disadvantages, hardware implications, performance implications, memory requirements, dependency requirements, licensing implications, cross-platform compatibility, and maintenance implications.

Record repository commit hashes or versions when inspecting reference implementations. Do not allow documentation to become an excuse for avoiding actual implementation. Once the foundational architecture is established, immediately begin implementing a working vertical slice.

## 5. Proposed technical architecture

Use the following as the initial architectural direction, subject to evidence-based refinement.

### Desktop editor

Preferred starting point: C++, Dear ImGui with docking support, SDL3 or SDL2, CMake, and a lightweight desktop graphics backend. Evaluate OpenGL and bgfx for desktop rendering. Ensure compatibility with Apple Silicon and modern macOS graphics requirements. Do not assume a desktop OpenGL feature is available on every platform. Consider alternative UI frameworks only if they offer a substantial improvement in editor maintainability or usability.

The editor must support dockable windows, native file dialogs, keyboard shortcuts, drag-and-drop, multiple viewports where appropriate, high-DPI displays, configurable layouts, native filesystem integration, responsive background asset processing, dark and light themes, and accessible controls.

### Native PS2 runtime

Use C and carefully selected C++ language features, PS2Build, compatible PS2SDK libraries where appropriate, native GS rendering, DMA-based command submission, VU1 microprograms, VU0 acceleration where beneficial, explicit memory ownership, and fixed-capacity runtime structures.

Select the C++ standard based on actual toolchain support and generated code characteristics. Avoid unnecessary dynamic allocations, virtual dispatch in hot paths, exceptions, RTTI, and heavyweight standard-library facilities in the console runtime where measurements justify doing so. Do not blindly disable useful language features or optimize based on assumptions.

### Desktop runtime

Create a separate lightweight host runtime for rapid gameplay testing. Share scene semantics, gameplay logic, component definitions, scripting APIs, input action definitions, collision behavior, animation state, resource identifiers, and asset loading interfaces.

The desktop runtime should not share PS2-specific low-level rendering code unnecessarily. Define a narrow rendering abstraction around operations that the PS2 can actually perform. The desktop renderer should reproduce the PS2 renderer's supported behavior as closely as reasonably possible.

## 6. Recommended project structure

```text
engine/
  core/
  runtime/
    common/
    ps2/
      ee/
      iop/
      vu/
      graphics/
      audio/
      storage/
      input/
    desktop/
  renderer/
    common/
    ps2/
    desktop/
  physics/
  animation/
  scripting/
  assets/
  serialization/
editor/
  app/
  panels/
  viewport/
  inspector/
  hierarchy/
  asset_browser/
  project_manager/
  build_manager/
  profiler/
  settings/
  widgets/
tools/
  asset_cooker/
  texture_converter/
  mesh_converter/
  audio_converter/
  scene_compiler/
  package_builder/
  hardware_validator/
  emulator_runner/
templates/
  empty/
  platformer_2d/
  topdown_2d/
  firstperson_3d/
  thirdperson_3d/
samples/
  hello_ps2/
  sprite_demo/
  tilemap_demo/
  textured_cube/
  lighting_demo/
  audio_demo/
  animation_demo/
  streaming_demo/
  mixed_2d_3d/
  hardware_benchmark/
tests/
  unit/
  integration/
  assets/
  emulator/
  regression/
  hardware/
docs/
third_party/
scripts/
cmake/
.github/workflows/
CMakeLists.txt
README.md
LICENSE
THIRD_PARTY_NOTICES.md
CLAUDE.md
```

Modify this structure if a better organization is identified. Do not introduce unnecessary directories, empty systems, or placeholder implementations simply to make the project look larger. Maintain a clear separation between host-only code and PS2-targeted code.

## 7. PlayStation 2 hardware restrictions

The runtime must be explicitly designed around retail PlayStation 2 hardware.

| Hardware resource | Capacity |
|---|---:|
| Emotion Engine main RAM | 32 MiB |
| GS local memory | 4 MiB |
| IOP RAM | 2 MiB |
| SPU2 sound memory | 2 MiB |
| EE scratchpad | 16 KiB |
| VU0 data memory | 4 KiB |
| VU0 microprogram memory | 4 KiB |
| VU1 data memory | 16 KiB |
| VU1 microprogram memory | 16 KiB |
| Emotion Engine clock | Approximately 294.9 MHz |

Verify these values against trustworthy hardware documentation. These are separate memory domains, not interchangeable resources. Never assume all nominal memory is available to game assets.

Account for kernel and system reservations, executable code, static data, BSS, stack, heap, runtime allocators, DMA buffers, IOP modules, audio streaming buffers, file-system buffers, temporary asset decoding buffers, scene transition overlap, resource fragmentation, framebuffers and depth buffers.

Design for stable 30 FPS for demanding 3D games and stable 60 FPS for lightweight 3D and 2D games. Include PAL-compatible timing targets where appropriate. Do not claim that all games can achieve these targets regardless of complexity. The editor must help developers understand what is realistic.

## 8. Hardware-aware memory architecture

Implement explicit memory management rather than allowing uncontrolled heap growth. Investigate and implement appropriate combinations of linear allocators, frame allocators, arena allocators, fixed-size pools, scene allocators, resource allocators, streaming buffers, DMA-aligned allocation, stack allocation for bounded temporary data, and allocation tracking.

Avoid allocating and freeing large numbers of objects every frame. Provide an engine-wide resource manager with explicit resource ownership, reference tracking, stable asset identifiers, residency tracking, resource unloading, duplicate asset elimination, configurable memory budgets, high-watermark reporting, allocation failure handling, and resource lifetime validation.

Implement scene transitions without requiring two complete levels to coexist in memory. Support incremental scene unloading and loading where appropriate. Prevent memory fragmentation and unbounded cache growth. Implement graceful failure when memory is exhausted. A failed asset allocation must never silently corrupt the heap.

### Initial example EE RAM budget

| Category | Proposed allocation |
|---|---:|
| Runtime, executable, static data and system overhead | 5 MiB |
| Scene objects and gameplay state | 3 MiB |
| Geometry and animation | 5 MiB |
| Texture staging and residency data | 4 MiB |
| Audio and file-streaming buffers | 2 MiB |
| Rendering and DMA buffers | 2 MiB |
| Physics and scripting | 2 MiB |
| Temporary working memory | 2 MiB |
| Safety reserve | 7 MiB |
| Total | 32 MiB |

Use this only as an initial configurable design target. Replace these estimates with measured allocations as development progresses. Do not hard-code this distribution into all games. A 2D platformer and a large 3D environment should have different resource profiles. The actual usable memory must be determined from runtime measurements and linker information.

## 9. Native PS2 3D renderer

The renderer is one of the most important components of this engine. It must be designed for the Graphics Synthesizer and Vector Units, not for modern programmable graphics hardware.

### 9.1 Rendering foundation

Implement or integrate native GS initialization, video mode configuration, framebuffer allocation, depth-buffer allocation, DMA command submission, GIF packet construction, VIF packet construction, VU1 microprogram management, texture uploads, GS state caching, synchronization, double buffering, VSync handling, and configurable render resolution.

Evaluate gsKit and related libraries as foundational components. Avoid reinventing reliable low-level functionality without justification. Implement specialized hardware paths where existing libraries are insufficient.

### 9.2 VU1 geometry processing

Investigate efficient VU1 implementations for vertex transformation, projection, perspective division, texture coordinate processing, vertex lighting, geometry clipping, triangle rejection, fog calculations, skeletal animation where practical, morph animation, and batch processing.

Investigate VIF unpacking, appropriate vertex layouts, and double-buffered VU1 workloads. Minimize unnecessary EE-side processing of geometry. Avoid per-vertex CPU transformations when they can be efficiently handled by VU1.

Design microprograms with consideration for VU instruction scheduling, pipeline dependencies, register pressure, local memory limits, microprogram size, DMA transfer sizes, input/output layouts, and synchronization stalls. Compare different implementations using measured performance. Maintain a simple fallback rendering path for debugging and correctness validation.

### 9.3 Geometry submission

Support static meshes, indexed source meshes, hardware-appropriate cooked geometry, mesh sections, triangle lists, triangle strips where beneficial, material batching, shared mesh resources, repeated object rendering, bounding boxes, bounding spheres, frustum culling, distance culling, and level-of-detail meshes.

Do not assume modern GPU-style indexed rendering or instancing is available on the GS. Convert desktop mesh representations offline into layouts appropriate for the PS2 pipeline. Avoid submitting invisible geometry. Investigate offline mesh partitioning into VU-compatible batches.

### 9.4 World visibility and scalability

Implement a simple visibility system first, then evaluate spatial grids, octrees, bounding-volume hierarchies, room and portal systems, offline potentially visible sets, chunk-based worlds, static geometry batching, and distance-based object residency.

Do not require complex visibility systems for small games. Allow developers to select the appropriate visibility system for their project. Create tools that visualize scene partitioning, object visibility, draw distance, and resource residency.

### 9.5 Materials and lighting

Implement a constrained material system reflecting actual PS2 capabilities. Support untextured and textured materials, vertex colors, unlit materials, ambient lighting, directional lighting, limited point lighting, baked vertex lighting, baked lightmaps, alpha testing, alpha blending, additive blending, fog, and environment mapping where practical.

Evaluate optional effects such as decals, blob shadows, projected shadows, reflection techniques, multipass detail textures, and particle effects. Every optional effect must have an associated cost estimate and documented hardware implementation.

Do not implement a modern PBR pipeline as the default. Do not expose arbitrary modern GLSL, HLSL, compute shaders, or unsupported graphics features to PS2 game developers. The material editor should only expose effects that can actually be reproduced by the PS2 runtime.

### 9.6 Performance priorities

Optimize for stable frame pacing, low EE processing overhead, low GS state-switching overhead, efficient DMA utilization, reduced VU stalls, reduced texture uploads, reduced overdraw, predictable memory access, low render submission overhead, and minimal unnecessary synchronization.

Do not optimize solely for theoretical triangle throughput. Real game workloads include gameplay logic, audio, collision, animation, storage, and user interface rendering. Measure the combined workload.

## 10. GS video memory management

Implement an explicit GS memory allocator. GS memory is shared between framebuffers, depth buffers, textures, CLUT palettes, render targets, and temporary rendering resources.

Develop a hardware-aware allocation calculator that accounts for GS page layouts, alignment, and pixel storage formats. For example, a nominal 640×448 framebuffer at 32 bits per pixel requires approximately 1.09 MiB before additional layout and alignment considerations. Two such framebuffers and one 32-bit depth buffer would nominally consume approximately 3.28 MiB of the available 4 MiB. This leaves very limited texture memory. The engine must expose these tradeoffs clearly.

Support suitable combinations of PSMCT32, PSMCT24, PSMCT16, PSMT8, PSMT4, and compatible depth-buffer formats. Account for the actual GS storage footprint rather than treating all pixel formats as tightly packed linear buffers.

Implement texture residency tracking, palette management, texture upload scheduling, duplicate texture elimination, static texture atlases, texture grouping, eviction policies, upload bandwidth limits, per-frame upload budgets, and texture prefetching.

Prevent texture eviction and re-upload loops from causing major frame-time spikes. When possible, reduce unnecessary transfers through smarter residency management before lowering visual quality.

## 11. Native 2D rendering system

2D development must be treated as a first-class feature. Do not merely simulate 2D through an inefficient general-purpose 3D pipeline.

Implement hardware-accelerated sprite rendering, sprite sheets, texture atlases, animated sprites, tilemaps, multiple tilemap layers, tile collision, orthographic cameras, camera scrolling, pixel-perfect rendering options, sprite rotation, sprite scaling, sprite flipping, color modulation, alpha blending, parallax backgrounds, bitmap fonts, UI rendering, nine-slice panels, scissor clipping, and render ordering.

Investigate specialized GS sprite primitives and efficient batching. Design the 2D renderer to handle many sprites without unnecessary per-sprite CPU overhead.

Support platformers, top-down RPGs, side-scrolling action games, fighting games, puzzle games, visual novels, and shoot-em-ups. Allow developers to combine 2D sprites and 3D geometry in the same scene. Support 2.5D gameplay.

Include a visual tilemap editor with painting, erasing, rectangle filling, layers, collision tiles, and tileset selection.

## 12. Physics and collision

Develop lightweight physics appropriate for the PS2. Do not automatically integrate a large modern physics engine. Evaluate existing lightweight physics libraries only after reviewing their memory requirements, instruction usage, licensing, and cross-platform behavior.

**2D physics:** Axis-aligned bounding boxes, circles, tile collision, collision layers, collision masks, trigger volumes, kinematic bodies, basic dynamic bodies, gravity, velocity, raycasts, and platformer character controllers.

**3D physics:** Bounding boxes, spheres, capsules, plane collision, raycasts, static triangle-mesh collision, character controllers, trigger volumes, spatial broad-phase acceleration, and simple dynamic rigid bodies when practical.

Prioritize robust character movement and game-oriented collision over highly complex rigid-body simulation. Avoid unnecessary physics calculations for inactive or distant objects.

Implement fixed-step simulation with a bounded catch-up policy. Never allow an overloaded frame to trigger an uncontrolled number of additional simulation ticks. Avoid the cascading performance failure where missed frames generate additional CPU work, causing increasingly severe frame-time spikes.

Provide debug visualization of collision shapes, raycasts, contact points, and broad-phase structures.

## 13. Scene and entity architecture

The desktop editor should use an intuitive scene hierarchy similar to Godot or Unity. The runtime must use efficient data structures appropriate for the PS2.

Evaluate lightweight entity-component architecture, sparse-set component storage, packed component arrays, stable numeric identifiers, generation-based entity handles, and parent-child transforms. Avoid heavyweight object-per-component architectures with uncontrolled allocation. Consider using a user-friendly hierarchical scene representation in the editor and flattening or optimizing it during cooking.

Support components such as Transform2D, Transform3D, SpriteRenderer, AnimatedSprite, Tilemap, MeshRenderer, Camera2D, Camera3D, DirectionalLight, PointLight, CollisionShape2D, CollisionShape3D, CharacterController, Rigidbody, AudioSource, AudioListener, AnimationPlayer, ParticleEmitter, Script, UIElement, Trigger, SceneLoader, and VisibilityGroup.

Every component must have clearly documented runtime overhead. Avoid updating components that do not need to be updated.

Support prefabs or reusable scenes, component enable/disable, entity activation, tags, layers, signals or events, scene transitions, persistent game objects, and object pooling. Use bounded event queues where appropriate.

## 14. Gameplay scripting and programming

Make gameplay development approachable without compromising PS2 performance. Implement native C or C++ gameplay components as the primary high-performance programming option. Evaluate lightweight Lua scripting as an optional layer.

Investigate Lua version compatibility, interpreter memory usage, binary size, garbage collector behavior, instruction execution overhead, native bindings, and script resource limits.

Do not introduce a full .NET or C# runtime onto the PS2 without compelling measured evidence. Do not require a heavyweight managed runtime to build games.

Provide scripting interfaces for entity access, transforms, input, movement, collision, animation, audio, scene transitions, timers, UI, game state, save data, and resource loading.

Expose a simple lifecycle comparable to:

```cpp
OnCreate()
OnStart()
OnUpdate(deltaTime)
OnFixedUpdate(deltaTime)
OnCollisionEnter(other)
OnCollisionExit(other)
OnDestroy()
```

These names are illustrative and may be adapted to the final API. Implement controlled script execution. Prevent scripts from accidentally producing unlimited allocations, unbounded event queues, or excessively expensive update loops. Use host-side compilation or preprocessing where beneficial. Allow gameplay logic to be tested on the desktop before PS2 compilation.

Design a future visual scripting system that can compile to efficient gameplay code or bounded bytecode. Visual scripting is not required for the initial milestone.

## 15. Audio engine

Design a lightweight audio engine around SPU2 and the IOP. Investigate existing reliable PS2 audio libraries, including appropriate PS2SDK audio components.

Support sound effects, background music, looping, master volume, music volume, effects volume, audio channels, priority-based voice allocation, mono and stereo audio, basic spatial panning, distance attenuation, and streaming music.

Convert source audio offline into hardware-appropriate formats. Evaluate native SPU ADPCM for sound effects and music where suitable. Support desktop importing of WAV, OGG, FLAC, and MP3 where decoder dependencies and licensing permit.

The PS2 runtime should not require expensive decoding of arbitrary desktop audio formats. Implement an audio cooker with resampling, mono/stereo conversion, ADPCM encoding, loop points, loudness and clipping inspection, duration reporting, and memory footprint estimation.

Prevent audio streaming from blocking rendering or gameplay. Maintain bounded streaming buffers. Avoid unnecessary uploads to SPU2 memory. Investigate IOP-side work distribution without overwhelming the IOP or SIF communication. Provide audio memory and voice usage statistics in the editor.

## 16. Asset importing and cooking

The asset pipeline must be a major part of the engine. The desktop editor should work with common source formats. The console runtime should load efficient, preprocessed binary resources.

Never require the PS2 to parse large glTF files, OBJ text files, PNG files, or complex editor project files during normal gameplay when offline conversion can eliminate that work.

### 16.1 Texture cooker

Support PNG, BMP, TGA, and JPEG. Provide configurable conversion to PS2-appropriate texture formats. Support palette quantization, 4-bit and 8-bit indexed textures, 16-bit and 32-bit formats where appropriate, alpha handling, texture swizzling where beneficial, resizing, mipmap generation, texture atlases, texture deduplication, and format recommendations.

Provide visual comparisons between original and cooked textures. Display actual memory savings. Do not automatically destroy important visual quality. Expose source-versus-cooked comparisons and allow developers to choose quality settings.

### 16.2 Mesh cooker

Support glTF, GLB, and OBJ. Evaluate additional formats later. Process positions, texture coordinates, normals, vertex colors, material assignments, animation data, skeletons, bounding volumes, and collision geometry.

Perform appropriate offline optimization: duplicate vertex elimination, degenerate triangle removal, mesh partitioning, quantization, vertex layout optimization, VU batch generation, material grouping, LOD generation where suitable, static geometry baking, and collision mesh simplification.

Use quantization only where visual error is acceptable. Support artist-defined LODs.

### 16.3 Scene cooker

Convert human-readable editor scenes into compact runtime binaries. Include entity definitions, component arrays, hierarchies, asset references, resource dependencies, visibility groups, collision data, animation references, and startup configuration.

Use versioned formats with explicit data sizes and alignment. Do not serialize raw C++ object layouts or pointers.

### 16.4 Asset database

Implement stable asset IDs, metadata files, import settings, dependency tracking, incremental cooking, content hashing, asset references, missing-asset detection, thumbnail generation, search and filtering, reimporting, and duplicate asset detection.

Changing an asset should not require recompiling the entire engine. Keep asset cooking separate from executable compilation whenever practical. Support deterministic and reproducible output.

## 17. File formats and asset packaging

Define documented binary formats for meshes, textures, animations, audio, scenes, tilemaps, fonts, material definitions, collision geometry, and resource manifests.

Implement robust format validation. Use magic numbers, format versions, explicit integer widths, explicit endianness, defined alignment, resource offsets, length fields, and optional checksums. Validate all offsets and sizes before reading or allocating data.

Consider a custom archive format for distributing cooked assets.

Example conceptual export:

```text
GAME/
  GAME.ELF
  GAME.PAK
  CONFIG.BIN
  README.txt
```

Potential ISO layout:

```text
SYSTEM.CNF
GAME.ELF
GAME.PAK
CONFIG.BIN
```

These are initial examples, not final format requirements. The archive should support indexed lookup, efficient seeking, aligned resource boundaries, sequential reading, asset grouping, optional block compression, streaming, and minimal runtime parsing.

Avoid excessive compression if decompression creates CPU bottlenecks. Benchmark uncompressed, lightweight compressed, and selectively compressed assets. Use storage-aware layouts. Frequently accessed resources should not require repeated expensive random reads.

## 18. Storage and streaming

Create a storage abstraction supporting hardware-appropriate paths. Investigate compatibility with USB mass storage, internal HDD, memory cards, MMCE, optical media, host filesystem, and network loading where appropriate.

Support individual backends only when the necessary drivers and SDK components are available and validated. Do not assume all devices have the same performance or seek characteristics. Account for the PS2's relatively slow USB interface.

Implement bounded asynchronous or cooperative loading, read-ahead, chunked asset loading, aligned reads, asset prefetching, scene-loading progress, file handle management, bounded caching, explicit residency groups, and I/O prioritization.

Avoid blocking reads in frame-critical code. Avoid repeated open/close operations and small random reads during active gameplay.

Prevent the following performance failure:

1. Resource eviction occurs.
2. An asset must be reread.
3. Blocking storage access causes a frame miss.
4. Simulation performs excessive catch-up work.
5. CPU pressure increases.
6. Additional resources are evicted.
7. The game enters a persistent lag-spike cycle.

Design explicit limits and instrumentation to identify and prevent this behavior.

## 19. Desktop graphical editor

The editor must be a professional, functional application. It should be inspired by the usability of Godot, Unity, Blender, and modern game development tools.

Do not create a generic web dashboard pretending to be a game engine. The application must contain a real interactive scene viewport and game-development workflow.

### Main editor layout

Design a dockable interface similar to:

```text
-----------------------------------------------------
File Edit View Scene Assets Project Build Tools Help
-----------------------------------------------------
             Play   Pause   Stop   PCSX2   Export
-----------------------------------------------------
Scene       |                       | Inspector
Hierarchy   |     Scene Viewport    | Properties
            |                       | Components
            |                       |
-----------------------------------------------------
Assets      | Console | Profiler | PS2 Budget
-----------------------------------------------------
```

Support customizable window layouts.

### Project manager

Implement a startup project manager featuring create project, open project, recent projects, project location, project templates, engine version, PS2Build detection, PCSX2 detection, and project settings.

A user should be able to create and run a basic game without manually creating build files.

### Scene hierarchy

Support adding, removing, renaming, duplicating, parenting, and reordering entities; drag-and-drop; search; visibility toggling; prefab creation; and scene organization.

### Inspector

Expose editable component properties. Support numeric inputs, vector inputs, transform properties, color selection, resource assignment, checkboxes, enum selection, component addition and removal, reset to defaults, property tooltips, and hardware cost warnings.

### 3D viewport

Implement perspective view, orthographic views, grid, camera navigation, object selection, multi-selection, translation gizmos, rotation gizmos, scale gizmos, bounding volumes, camera preview, collision visualization, light visualization, wireframe mode, and scene statistics.

### 2D viewport

Implement pan, zoom, grid snapping, sprite selection, drag-and-drop sprites, tilemap editing, layer visualization, camera bounds, collision visualization, and pixel-perfect preview.

### Asset browser

Implement folder navigation, asset import, drag-and-drop, asset thumbnails, filtering, search, rename, move, delete with reference validation, import settings, reimport, asset dependency visualization, and cooked resource inspection.

### Material editor

Allow developers to configure hardware-supported material properties. Display estimated costs associated with texture format, texture dimensions, blending, multipass rendering, lighting, transparency, and overdraw.

### Animation editor

Initially support sprite animation, transform animation, animation clips, keyframes, playback speed, looping, and animation preview.

Expand later to skeletal animation, morph animation, animation state machines, and animation blending.

### UI editor

Provide a lightweight system for menus, HUDs, labels, buttons, images, health bars, progress bars, dialogue boxes, panels, controller navigation, anchors, and safe-area guides.

All user interface elements must be exportable to the native PS2 runtime. Do not rely on the desktop editor GUI library for in-game UI.

### Editor usability

Implement undo and redo, autosaving, crash recovery, keyboard shortcuts, unsaved-change indicators, clear error messages, build output logs, progress indicators, cancellable background operations, and project migration support.

Do not block the editor UI during long compilation or asset-cooking operations.

## 20. PS2 hardware budget inspector

This is a flagship feature. Create a dedicated panel that informs developers whether their projects are appropriate for actual PlayStation 2 hardware.

It must report:

### Memory

- Estimated EE memory.
- Measured EE memory when connected to a runtime.
- Executable size.
- Heap usage.
- Stack usage or estimates.
- Allocation high-watermarks.
- Scene memory.
- Geometry memory.
- Texture staging memory.
- Animation memory.
- Audio buffers.
- Physics memory.
- Script memory.
- DMA buffers.
- Temporary allocations.
- Safety reserve.

### GS memory

- Framebuffer usage.
- Depth-buffer usage.
- Texture usage.
- CLUT usage.
- Texture residency.
- Texture upload volume.
- Eviction count.
- Fragmentation indicators.

### IOP and SPU2

- IOP module memory where measurable.
- IOP heap usage where measurable.
- Audio sample memory.
- Audio streaming buffers.
- Active audio voices.
- Audio underruns.

### Rendering

- Visible triangles.
- Submitted triangles.
- Culled objects.
- Render batches.
- GS state changes.
- Texture switches.
- VU submissions.
- DMA packet sizes.
- Texture uploads per frame.
- Transparent object counts.
- Estimated overdraw where practical.

### Performance

- Average FPS.
- Frame time.
- Minimum FPS.
- Frame-time percentiles.
- Worst frame times.
- Gameplay update time.
- Rendering submission time.
- Physics time.
- Animation time.
- Scripting time.
- Storage wait time.
- Audio processing time.
- Synchronization wait time.

Distinguish between calculated resource costs, estimated performance costs, measured runtime values, and values unavailable on the current platform. Never display fabricated hardware measurements.

Provide clearly understandable warnings such as:

- This scene exceeds its configured EE RAM budget.
- This texture cannot fit within the current GS residency allocation.
- This framebuffer configuration leaves insufficient texture memory.
- Too many unique materials are increasing rendering overhead.
- Excessive transparency may cause GS fill-rate bottlenecks.
- This mesh is too expensive for the selected performance profile.
- This audio asset exceeds the configured sample memory budget.
- Scene transition memory may exceed available RAM.

Allow warnings to navigate directly to the problematic asset or scene object.

## 21. Configurable performance profiles

Create profiles suitable for different game types.

### 2D performance profile

Designed for platformers, RPGs, puzzle games, fighting games, and sprite-based action games.

Prioritize stable 60 FPS where achievable, sprite batching, tilemap efficiency, pixel-perfect rendering, and predictable resource residency.

### Balanced 3D profile

Designed for third-person games, adventure games, racing games, and moderate 3D environments.

Prioritize stable frame pacing, efficient geometry submission, reasonable lighting, efficient texture formats, and visibility management.

### Large-world 3D profile

Designed for FPS games, large maps, dense environments, and streaming worlds.

Prioritize stable 30 FPS where achievable, spatial partitioning, resource residency, asynchronous loading, LODs, static batching, and predictable memory usage.

### Custom profile

Allow users to configure target FPS, resolution, color-buffer format, depth-buffer format, RAM budgets, GS memory budgets, texture format preferences, physics limits, script limits, streaming budgets, visible geometry targets, audio budgets, and resource pool capacities.

Performance profiles should guide developers, not pretend that a fixed polygon count guarantees performance. Do not impose arbitrary universal hardware limits. Derive recommendations from benchmark data and actual workload characteristics.

## 22. PS2 visual preview

Implement a desktop preview mode that helps developers understand how their games will appear on the PS2.

Provide optional previews for native game resolution, 4:3 aspect ratio, widescreen configurations, texture quantization, indexed texture palettes, vertex lighting, hardware-compatible blending, fog, texture filtering, framebuffer color precision, dithering, interlaced display behavior where practical, and safe areas.

Do not confuse visual simulation with actual hardware emulation. Do not artificially impose PS1-style affine texture warping or geometry instability on PS2 games unless the developer explicitly selects a stylistic effect.

The PS2 is capable of perspective-correct texturing and visually sophisticated games. The engine should help developers achieve the highest visual quality possible within hardware constraints.

## 23. Desktop testing

Implement a Play button that launches the game using the desktop runtime. Provide play, pause, stop, restart, frame stepping where practical, debug output, input mapping, gamepad support, scene inspection, and runtime statistics.

Prefer running gameplay in an isolated process when doing so improves editor stability. A crashing game should not crash the entire editor.

Ensure the desktop runtime and PS2 runtime consume compatible cooked assets. Desktop testing must not allow unsupported functionality to silently enter the project.

Implement a strict PS2 compatibility mode that validates component usage, asset formats, and supported rendering behavior. Clearly communicate that desktop FPS is not equivalent to real PS2 performance.

## 24. PCSX2 integration

Implement one-click PCSX2 testing.

The editor should:

1. Validate the project.
2. Cook modified assets.
3. Generate or update the PS2Build project.
4. Compile the PS2 executable.
5. Prepare required game assets.
6. Launch PCSX2 with the appropriate documented arguments.
7. Display build and runtime output where available.

Detect existing PCSX2 installations. Support manual executable selection. Support Windows, macOS, and Linux paths.

Do not redistribute a commercial PS2 BIOS. Require the user to configure their own lawful PCSX2 environment.

Evaluate PCSX2 MCP and PINE integration where supported. If available, use PCSX2 MCP for development tasks including emulator state inspection, automated test execution, screenshots, memory inspection, debugging, performance analysis, and reproduction of crashes.

Do not make MCP mandatory for ordinary engine users. MCP is primarily a development and automation integration.

Support multiple emulator instances when needed, with separate communication endpoints and project-specific configurations. Do not allow one test process to overwrite another process's build or emulator state.

## 25. Native hardware testing and deployment

Provide export options suitable for actual retail consoles.

### Standard homebrew export

Produce native PS2 ELF, cooked game data, appropriate configuration files, and installation instructions. The ELF must be compiled for the correct PS2 target using PS2Build.

### ISO export

Where practical, provide a bootable homebrew ISO containing SYSTEM.CNF, native PS2 executable, cooked assets, and required configuration.

Validate filenames, paths, filesystem structure, and boot configuration. Do not claim compatibility with every PS2 loading method. Document tested methods.

### Additional deployment options

Investigate copying to USB, HDD-compatible directories, MMCE-compatible deployment, network-based development loading, and host-based asset testing. Support these through validated platform integrations. Do not require users to modify protected system software.

Add a hardware test checklist covering Fat PS2 models, Slim PS2 models, cold boot, game startup, controller input, audio playback, scene loading, repeated scene transitions, long play sessions, memory pressure, storage errors, and game shutdown.

Clearly differentiate emulator-verified and hardware-verified features.

## 26. PS2Build integration requirements

Create a dedicated PS2Build integration module.

Responsibilities include:

- Detecting an installed PS2Build executable.
- Querying its version using documented functionality.
- Validating SDK installation.
- Checking required packages.
- Displaying actionable setup errors.
- Generating ps2.yaml files.
- Managing project-specific dependencies.
- Selecting supported build configurations.
- Invoking builds.
- Capturing standard output and error output.
- Parsing supported diagnostic formats.
- Reporting build progress.
- Locating generated ELF files.
- Recording build metadata.

Support debug builds, release builds, profiling builds, clean builds, and incremental builds.

Evaluate LLVM and GCC where both are available. Compare binary size, runtime performance, generated assembly, floating-point behavior, hardware correctness, stability, VU integration, and optimization flags.

Do not assume higher optimization levels always produce better real hardware performance. Benchmark relevant combinations of optimization flags. Track compiler versions and build options in exported build manifests.

Use the official PS2Build workflow rather than introducing unnecessary Makefile or Docker dependencies. The desktop editor may use CMake, but PS2Build must control native PS2 compilation.

## 27. Frame pacing and runtime scheduling

Design a predictable main loop. Separate input collection, fixed-step simulation, gameplay updates, animation, collision, visibility processing, render submission, audio updates, streaming, and presentation.

Support bounded fixed-step updates. Define explicit maximum catch-up steps. Prevent the simulation from entering a spiral of death under heavy workloads.

Handle 30 FPS, 60 FPS, PAL timing, VSync, variable desktop frame rates, slow frames, and scene loading.

Use an appropriate high-resolution timing source on each platform. Avoid gameplay logic that directly depends on render frame rate. Support interpolation where useful.

Do not introduce multithreading assumptions that conflict with the EE architecture. Investigate asynchronous hardware work through DMA, VU1, IOP, and appropriate synchronization.

## 28. Runtime performance profiler

Implement lightweight runtime instrumentation from the beginning. Use compile-time configurable instrumentation. Ensure release builds can disable profiling overhead.

Collect data through bounded profiling buffers, hardware counters where available, timing measurements, allocation tracking, resource events, and frame statistics.

Provide an optional connection between the runtime and the desktop editor. Evaluate network-based telemetry only when it can be implemented with bounded memory and negligible frame-time impact. Support local logs or captured profiling files as a fallback.

The profiler should include frame-time graph, subsystem timing, memory usage over time, texture residency events, asset load times, DMA transfer statistics, frame-time spikes, allocation failures, audio underruns, and worst-performing scenes.

Build benchmark scenes that isolate individual systems. Do not report emulator timing as definitive physical hardware timing.

## 29. Crash handling and diagnostics

Implement robust diagnostic systems. Support assertions, structured log messages, build identifiers, crash breadcrumbs, error codes, allocation failure reports, invalid resource reports, scene loading failures, DMA synchronization diagnostics, and watchdog or heartbeat mechanisms where appropriate.

Investigate native exception handling and crash diagnostics supported by the toolchain.

Where reliable, provide a crash screen reporting error category, build version, last active subsystem, program counter, register information, memory usage, last loaded asset, last known scene, and frame counter.

Avoid introducing unstable crash-handling code that makes failures harder to diagnose. Provide debug symbol and map-file retention. Document how to associate hardware crashes with source code.

## 30. Project and scene file design

Use a human-readable editor project format. JSON is an acceptable initial choice.

Each project should include project name, project identifier, engine version, format version, startup scene, input configuration, rendering configuration, audio configuration, physics configuration, hardware budgets, performance profile, build settings, and asset database references.

Use relative paths whenever possible. Do not store machine-specific SDK paths inside shared game projects. Store local toolchain and emulator paths in user-specific editor settings.

Support source control. Avoid committing generated caches and temporary build outputs. Use versioned project formats. Implement migration functions and backups before applying destructive project migrations. Ensure scene files remain reasonably readable and mergeable.

Compile editor files into efficient runtime binary representations during export.

## 31. Input system

Implement a unified input action system. Allow developers to define logical actions such as Move, Jump, Attack, Interact, Pause, Confirm, and Cancel.

Support DualShock 2 digital buttons, analog sticks, analog pressure information where available and useful, vibration, multiple controllers, controller connection and disconnection, dead zones, and input remapping.

The desktop runtime should support keyboard, mouse, and compatible gamepads.

Allow input actions to map differently between desktop and PS2 without changing gameplay code. The PS2 export validator must warn when a required gameplay action is only bound to unsupported desktop input devices.

## 32. Save systems

Implement a lightweight save-data abstraction. Support memory card saves, configurable project save directories, save slots, settings, save versioning, checksums where appropriate, corruption detection, and atomic or recoverable save strategies where supported.

Do not write to memory cards every frame. Avoid unnecessary filesystem activity. Handle unavailable or full storage gracefully. Investigate PS2 memory card directory conventions and homebrew save compatibility.

## 33. Build system and continuous integration

Create reproducible workflows for Windows editor compilation, macOS editor compilation, Linux editor compilation, native PS2 runtime compilation, asset cooker compilation, automated tests, and sample game builds.

Where infrastructure permits, use CI platform matrices. Test supported host architectures, including ARM64 where the required dependencies and PS2Build toolchain are available.

Include dependency version pinning, build instructions, automated formatting, static analysis, unit tests, integration tests, and artifact generation.

Produce platform-appropriate editor packages:

- Windows portable ZIP and optional installer.
- macOS application bundle.
- Linux portable package or AppImage where practical.

Do not require developers to install a complete desktop C++ toolchain merely to run a packaged editor unless their project includes native gameplay code requiring it. Clearly document required build dependencies.

## 34. Automated testing strategy

Testing must be implemented throughout development.

### Host-side unit testing

Test mathematics, serialization, entity handles, scene hierarchy, resource ownership, allocators, input mapping, collision, asset cooking, archive reading, project migration, and configuration validation.

### Asset format testing

Test invalid headers, invalid offsets, corrupted resources, oversized resources, empty resources, missing dependencies, integer overflow, unexpected file versions, and malformed scene data. Use fuzz testing for file parsers where practical.

### Emulator testing

Create automated scenarios covering boot, clear screen, sprite rendering, texture rendering, triangle rendering, camera movement, audio playback, controller input, scene transitions, animation, resource unloading, and memory pressure.

Use PCSX2 MCP where available. Use deterministic game inputs and observable expected results.

### Hardware regression testing

Create repeatable test builds for physical consoles. Record console model, storage device, build identifier, compiler version, rendering configuration, average FPS, frame-time statistics, memory high-watermarks, observed graphical defects, audio defects, crashes, and test duration.

Do not mark a hardware test as passed unless it was actually performed.

## 35. Sample games and demonstrations

Create practical sample projects that demonstrate genuine engine functionality. Do not use copyrighted commercial game assets. Create original procedural or permissively licensed assets.

### Sample 1: 2D platformer

Include player movement, jumping, tilemap collision, animated sprites, camera scrolling, collectibles, audio, HUD, and scene transitions.

### Sample 2: Top-down 2D RPG

Include tilemap layers, character movement, NPC interaction, dialogue, inventory, scene transitions, and save data.

### Sample 3: 3D first-person demo

Include textured environment, first-person camera, controller movement, collision, lighting, fog, interactive objects, and audio.

### Sample 4: 3D third-person demo

Include third-person camera, animated character, static environment, collision, animation transitions, and basic gameplay interactions.

### Sample 5: Hybrid 2D/3D demo

Include 3D environment, billboard sprites, 2D HUD, transparent materials, and menu navigation.

### Sample 6: Hardware benchmark suite

Include sprite stress test, geometry stress test, texture residency test, transparency and overdraw test, animation stress test, scene streaming test, audio stress test, physics stress test, and memory allocation stress test.

Make benchmark parameters configurable. Record results rather than asserting arbitrary hardware capabilities.

## 36. Development milestones

Develop the project in clearly defined, independently testable milestones. Every milestone must leave the repository in a working state.

### Milestone 0 — Research and environment

- Inspect all important references.
- Verify installed tools.
- Verify PS2Build.
- Identify available MCP servers.
- Establish architecture.
- Establish licensing policy.
- Create documentation.
- Create project structure.

Acceptance criteria:

- The selected technology stack is justified.
- The PS2 toolchain is confirmed or its absence is explicitly documented.
- The desktop build environment is identified.
- No major architectural assumptions remain undocumented.

### Milestone 1 — Minimal hardware runtime

Implement native PS2 executable, GS initialization, framebuffer configuration, main loop, basic input, basic timing, debug output, and memory tracking. Render a simple triangle or rectangle.

Acceptance criteria:

- Compile through PS2Build.
- Produce a valid PS2 ELF.
- Boot successfully in PCSX2.
- No uncontrolled memory growth.
- Prepare a physical hardware test build.

### Milestone 2 — Minimal desktop editor

Implement cross-platform application window, docking, project manager, scene hierarchy, inspector, asset browser, basic viewport, and build output console.

Acceptance criteria:

- Editor launches on the available development platform.
- Users can create, save, and reopen projects.
- The build system can be invoked from the GUI.
- Cross-platform build configurations exist.

### Milestone 3 — Complete editor-to-PS2 vertical slice

Implement scene serialization, basic asset importing, scene cooking, PS2Build generation, ELF export, and PCSX2 launch.

A user must be able to:

1. Create a project.
2. Add a visible object.
3. Change its properties.
4. Save the scene.
5. Press Build and Run.
6. Observe the same object running inside PCSX2.

This milestone is critical. Do not build dozens of isolated systems without proving the entire workflow.

### Milestone 4 — 2D engine

Implement sprites, textures, sprite batching, tilemaps, cameras, animation, input, collision, audio, and UI. Complete a playable 2D platformer.

### Milestone 5 — 3D engine

Implement mesh importing, cooked geometry, VU1 rendering, materials, cameras, lighting, culling, 3D collision, and static environments. Complete a playable 3D first-person demonstration.

### Milestone 6 — Hardware budget tools

Implement memory budgets, GS memory inspector, asset memory estimates, build validation, runtime profiling, performance warnings, and benchmark suite. Integrate the results directly into the editor.

### Milestone 7 — Gameplay systems

Implement native gameplay API, optional lightweight scripting, prefabs, events, timers, scene transitions, animation, and save systems.

### Milestone 8 — Advanced optimization

Implement and benchmark improved VU1 batching, texture residency, spatial partitioning, asset streaming, LODs, audio streaming, efficient animation, and advanced memory pools. Preserve visual quality wherever possible.

### Milestone 9 — Export and distribution

Implement ELF export, packaged asset archives, ISO export where validated, USB deployment, platform-specific editor packaging, CI release builds, and complete beginner documentation.

### Milestone 10 — Production readiness

Focus on long-duration stability, memory leak elimination, hardware compatibility, documentation, editor UX polish, error recovery, plugin or extension APIs, project migration, and performance regression prevention.

Do not rush milestones simply to claim feature completion.

## 37. Multi-agent development workflow

If agent teams, parallel subagents, or orchestration tools are available, use them carefully.

Suggested responsibilities:

**Architecture agent:** Engine architecture, technical decisions, API boundaries, dependency evaluation, integration review.

**PS2 rendering agent:** GS, VU1, VU0, DMA, texture management, rendering benchmarks.

**Desktop editor agent:** GUI, viewports, project manager, hierarchy, inspector, editor usability.

**Asset pipeline agent:** Texture conversion, mesh conversion, audio conversion, binary formats, packaging.

**Runtime systems agent:** Entities, memory, gameplay, physics, animation, input.

**Build and tooling agent:** PS2Build, CMake, CI, PCSX2, exporting, cross-platform packaging.

**QA and performance agent:** Test plans, regression testing, benchmarking, memory analysis, hardware validation.

Do not allow multiple agents to independently redesign shared interfaces. Establish shared architecture and contracts first. Use separate branches or worktrees when available. Assign explicit file ownership. Maintain a single integration authority.

If multiple agents require PCSX2 simultaneously, use separate emulator instances, separate PINE communication ports where supported, and isolated build directories. Never let agents interfere with each other's emulator state.

## 38. Licensing and legal compliance

Audit all third-party dependencies. Record repository, version, commit, license, copyright notices, modified files, and redistribution requirements.

Do not copy code from a reference repository until its license has been reviewed. Distinguish between architectural inspiration and direct code reuse. Prefer permissively licensed dependencies where practical.

Evaluate whether GPL or other copyleft dependencies affect the proposed engine distribution and exported games before integrating them. Do not assume every open-source project has compatible licensing.

Do not introduce proprietary commercial game code or assets from existing ports. Where a reference project contains potentially restricted content, inspect only the appropriate technical concepts and independently implement the required functionality.

Maintain THIRD_PARTY_NOTICES.md. Do not finalize the engine's license without documenting how the chosen dependencies affect that decision.

## 39. Documentation and beginner experience

Create a complete documentation system.

The beginner workflow should explain:

1. Install the editor.
2. Configure PS2Build.
3. Configure PCSX2.
4. Create a project.
5. Import assets.
6. Create a scene.
7. Add gameplay logic.
8. Test on the desktop.
9. Test in PCSX2.
10. Export to a real PlayStation 2.

Provide tutorials covering creating a 2D platformer, creating a top-down RPG, creating a 3D scene, importing Blender models, creating PS2-friendly textures, adding music and sound effects, building gameplay logic, creating menus, optimizing memory, understanding hardware limitations, and deploying to a real console.

Document the differences between desktop preview, PCSX2, and physical hardware. Provide practical recommendations for artists, level designers, and programmers.

## 40. Persistent development instructions

Create a CLAUDE.md file that maintains the essential project rules.

Include:

- PS2Build is mandatory.
- Physical hardware is the primary runtime target.
- The editor is a separate host application.
- Hardware budgets must be respected.
- Avoid uncontrolled runtime allocations.
- Do not fabricate test results.
- Do not modify reference repositories.
- Test before declaring implementation complete.
- Preserve working functionality.
- Maintain architectural documentation.
- Keep builds reproducible.
- Record benchmark changes.
- Prefer measured performance over assumptions.

Also maintain:

- DEVELOPMENT_STATUS.md
- CURRENT_TASK.md
- KNOWN_ISSUES.md
- BENCHMARK_RESULTS.md
- HARDWARE_TEST_RESULTS.md
- CHANGELOG.md

These files should allow a new Claude or Codex session to resume development without requiring the entire conversation history.

## 41. Immediate execution instructions

Begin by inspecting the current working directory. Determine whether the engine project already contains files or whether this is a new repository. Do not overwrite existing unrelated user work.

Detect installed tools, including PS2Build, available compilers, CMake, Git, PCSX2, and available MCP servers.

Use the PS2Build MCP server and PCSX2 MCP server if they are configured and operational. Research the supplied repositories and official documentation. Establish a concise architecture decision record.

Then implement the first functional vertical slice.

The first vertical slice should include:

- A basic cross-platform graphical editor.
- Project creation and loading.
- A scene hierarchy.
- An inspector.
- A minimal desktop viewport.
- Basic 2D sprite and 3D mesh representations.
- A shared scene format.
- A native PS2 runtime.
- PS2Build compilation.
- Cooked asset generation.
- ELF export.
- PCSX2 testing.

For initial development, focus on getting a small scene containing a textured 3D object and a 2D sprite to appear correctly in both the desktop preview and the PS2 runtime. Use procedural assets if necessary.

Do not spend excessive time on application branding, splash screens, icons, or decorative UI before the fundamental workflow functions.

Once this vertical slice is functional, progressively implement the remaining milestones.

If a dependency is unavailable, document the blocker and continue implementing independent components where possible.

Do not stop at a plan. Do not return only pseudocode. Implement actual source files. Compile locally. Run automated tests. Use available emulator integrations. Fix discovered issues. Keep the repository in a reproducible and maintainable state.

## 42. Required reporting after each development phase

Report what was implemented, files created or modified, architectural decisions, dependencies added, build commands used, actual build results, actual test results, emulator test results, hardware test results if performed, current memory footprint, current performance measurements if available, known limitations, remaining issues, and recommended next development task.

Do not claim unsupported results. Use clear labels for:

- Implemented.
- Tested on desktop.
- Tested in PCSX2.
- Tested on physical hardware.
- Experimental.
- Not implemented.

## 43. Final project vision

The completed engine should allow a developer to download a desktop application, create a game project, visually construct a 2D or 3D environment, import assets, implement gameplay, test instantly, understand PlayStation 2 hardware budgets, and export a native playable game for an actual console.

It should combine:

- The accessibility of Godot.
- The hardware specialization of Tyra.
- The visual workflows of Unity and Blender.
- The lightweight design philosophy of raylib.
- The practical hardware lessons learned from existing Casket Labs PS2 ports.
- The cross-platform development convenience of PS2Build.

The engine should enable developers to push the PlayStation 2 hardware as far as realistically possible without requiring every developer to become an expert in VU microprogramming, GS registers, DMA chains, or memory management.

The engine itself must handle those complexities responsibly. Do not impose unnecessarily low graphical limits. Do not deliberately make games look primitive.

The objective is to enable the best possible native PlayStation 2 games while maintaining stable performance, predictable memory consumption, and an approachable development workflow.

## Appendix A — Architecture overview and recommended stack

The editor and actual PS2 runtime should be completely separate. The editor may be sophisticated without introducing unnecessary overhead on the console. Use Godot as inspiration for the editor, Tyra as a reference for PS2-native rendering, and the existing ports as references for real hardware problems.

```text
Cross-platform game editor (Windows / macOS / Linux)
  Scene editor, 2D/3D viewport, script editor,
  asset manager, inspector, PS2 profiler
                      |
              Shared game project
             /                   \
     Desktop runtime           PS2 asset cooker
             |                        |
      Play in editor               PS2Build
                                      |
                                 PS2 runtime
                            ELF + game data / ISO
                                      |
                              PCSX2 / real PS2
```

| Component | Proposed technology |
|---|---|
| Engine runtime | Lightweight C/C++ |
| PS2 compilation | PS2Build |
| Desktop editor | C++ with Dear ImGui |
| Desktop windowing | SDL3 or SDL2 |
| Desktop rendering | Lightweight OpenGL or bgfx backend |
| PS2 rendering | Native GS, DMA, VIF and VU1 |
| Gameplay scripting | Native C++ and optional lightweight Lua |
| Project format | JSON |
| Runtime scene format | Cooked binary |
| 3D asset import | glTF, GLB, OBJ |
| 2D asset import | PNG, BMP, sprite sheets |
| Audio import | WAV, OGG converted offline |
| PS2 audio | SPU2-native ADPCM and bounded streaming |
| Emulator integration | PCSX2 and PCSX2 MCP |
| Desktop build system | CMake |
| Distribution | Standalone desktop packages |

These are proposed architectural choices rather than mandatory dependencies. Verify their suitability before committing to them. PS2Build provides native cross-platform tooling and YAML-based project definitions; verify the exact installation and command workflow using its official documentation.

### Illustrative hardware budget panel

| Resource | Example usage | Nominal capacity |
|---|---:|---:|
| Emotion Engine RAM | 19.4 MiB | 32 MiB |
| GS video memory | 3.2 MiB | 4 MiB |
| IOP memory | 1.1 MiB | 2 MiB |
| SPU2 audio memory | 0.9 MiB | 2 MiB |

Example target FPS: 60. Visible triangles: 8,240. Frame time: 14.2 ms. Example warning: texture memory approaching budget; consider indexed textures, smaller textures or adjusting residency groups.

These figures are illustrative, not measured performance. The actual editor must distinguish calculated memory requirements, estimated costs, and measurements obtained from the running game.

## Appendix B — Flagship features and identity

The six core differentiators are:

1. **Live hardware budget validation:** Identify problematic textures, geometry, memory allocations and scene configurations before testing on hardware.
2. **Automatic PS2 asset optimization:** Import ordinary Blender models, textures and music, then convert them into efficient hardware-native formats automatically.
3. **One-click PCSX2 testing:** Build, cook and launch the game directly from the editor without manually managing SDK commands.
4. **Native desktop preview:** Rapidly test gameplay without having to compile a PS2 executable after every change.
5. **Hardware-native optimization:** VU1 geometry processing, efficient DMA transfers, GS-aware materials and explicit resource residency.
6. **Standalone game exporting:** Produce legitimate homebrew games that do not require the engine editor or another interpreter application on the console.

Potential names, subject to availability and user approval:

| Name | Identity |
|---|---|
| Casket Engine | Directly associated with Casket Labs |
| Casket Studio | Emphasizes the visual development environment |
| Mortem Engine | Distinctive retro game engine identity |
| Relic Engine | Retro hardware development |
| Obsidian Engine | Dark, professional branding |
| Grave Engine | Minimal and recognizable |
| Coffin Engine | Strong association with Casket Labs |

Proposed pairing: Casket Engine for the runtime and Casket Studio for the graphical editor. Do not make branding a blocker for development.

Prioritize the complete editor-to-PS2 workflow before attempting sophisticated lighting, skeletal animation, large-world streaming or visual scripting. The most important initial achievement is being able to drag a textured model into the editor, press a button, and see that exact model running on physical PS2 hardware. Once that foundation works, everything else can be developed incrementally.

## Appendix C — Research limitations

The initial design is a proposed architecture, not a completed engine or source-code audit. The earlier attempt to retrieve the five user repositories through a GitHub connector was unsuccessful. Independently inspect the repositories and verify their current source code, licensing and implementation details before reusing anything. Treat all hardware and dependency details as requirements to verify against authoritative documentation. No reference repositories have been modified as part of preparing this prompt.

---

Begin research and implementation now.
