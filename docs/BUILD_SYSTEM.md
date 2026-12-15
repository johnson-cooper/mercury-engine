# Native build and export

The PS2 target uses PS2Build only. The desktop build and cooker may use CMake.
[The in-tree project](../runtime/ps2/ps2.yaml) builds the common C99 runtime,
EE backend and VU1 program into `game.elf`. Export it with `GAME.PAK` in
the same directory. A loader must pass the launch path as `argv[0]`. For USB
and memory card boots the runtime resets the IOP and loads its own drivers; see
[start-up by boot device](HARDWARE_VALIDATION.md#start-up-by-boot-device).
`node tools/hardware/package.mjs` builds the [hardware test package](HARDWARE_VALIDATION.md#hardware-test-build-untested-on-hardware).

## Build the standalone diagnostic

From `runtime/ps2`, run `ps2build build -c diag.yaml -o build/diagnostic --toolchain gcc`.
Use `build/diagnostic/bin/diag.elf` beside a freshly cooked default platformer
`GAME.PAK`. The hardware package creates both. This target selects its own
entry point outside ee/*.c, disables profiling, uses the same embedded IRXs
as the game, and omits card saves and project scripts. Start only from USB
or host. Check [the operator instructions](../tools/hardware/CHECKLIST.md)
before testing. The diagnostic replaces only its own P2EDIAG.TXT.

## Build the game

From the repository root in PowerShell with PS2Build and CMake on PATH,
use a fresh demo directory for `new`. For an existing project, cook it
directly and skip `new`.

```powershell
$b = 'runtime/ps2/build/host'
$demo = 'runtime/ps2/build/demo'
cmake -S . -B $b -G 'Visual Studio 17 2022' -A x64 -DP2E_BUILD_EDITOR=OFF
cmake --build $b --config Release --target p2cook --parallel 6
$app = "$b/Release/p2cook.exe"
& $app new $demo Demo
& $app cook "$demo/project.p2proj" "$demo/GAME.PAK"
Push-Location runtime/ps2
ps2build build --toolchain gcc
ps2build validate build/compile_commands.json
Copy-Item -Force build/demo/GAME.PAK build/bin/
Pop-Location
```

The resulting pair is under `runtime/ps2/build/bin/`. GCC validation reported
`build/compile_commands.json: 7 entries OK`. See [runtime evidence](HARDWARE_VALIDATION.md)
for the staged build, negative cases and desktop Game comparison.

Tested install from `ps2build version` on 2026-12-13

| Component | Version |
|---|---|
| ps2build and sdk-core | v2026.11.11 |
| sdk-world | v2026.11.05 |
| toolchain, tools, vcl, cmake | v2026.11.04 |
| llvm-toolchain | v1.0.0 |
| ninja | v1.13.2 |
| srxfixup | v2026.09.05 |

EE GCC identified itself as 15.3.1 20260823. GCC is the tested baseline.
LLVM linked the earlier T-002 probe with a debug compression warning.
The full backend has only been tested with GCC. Check float folding,
scheduling and optimization on console before changing defaults.

## Generator recipe for the editor

1. Resolve an explicit executable, capture version and component inventory, and
   compare with the export manifest. Use [installation guidance](https://ps2build.dev/guide/installation)
   for missing components. The documented hosts are Windows x64, glibc Linux
   x64 and Intel or Apple silicon macOS. The guide lists LLVM for Apple silicon
   but does not confirm Intel Mac LLVM. Only Windows was exercised here.
2. Read `ps2build schema` as JSON Schema draft 2020-12, following `$ref` into
   `$defs.Config` and `Target`. Use `ps2build explain --json` or `--section examples`.
   `explain --list` fails on this release. A schema pass alone cannot resolve
   files, packages or cross-target constraints.
3. Stage a generated project under a private build root. Emit UTF-8 YAML via a
   serializer, with a project name, optional toolchain, and ordered targets
   containing unique safe names, type and nonempty sources. Use normalized
   relative paths beneath the YAML directory. Keep artifact names separate
   from user display names. Explicit sorted source lists simplify diagnostics.
   Nonrecursive globs are supported, empty matches fail. Regenerate on changes
   and leave identical files untouched. Keep GAME.PAK separate from the link.
4. Stage common and backend sources **below** this root. In an isolated test
   `../../../common/src/*.c` generated `../common/src/math.o` and siblings
   relative to the output directory, escaping `-o` and risking collisions.
   Avoid parent traversal. Use the tested layout below.
5. Resolve `libs` against the selected packages, and use `headers` for
   include-only dependencies. Startup, kernel, cglue and cdvd are implicit on EE.
   `packages/core` and `packages/world` are beside the executable. LLVM uses
   `packages-llvm` when present. Record versions and hashes of custom
   `package.yaml` files and artifacts. A native custom package uses
   `ps2build install` with its manifest. Treat installation as provisioning,
   never a side effect of opening a project. Require preinstalled dependencies
   for offline builds. No offline disconnect test was run.
6. Run `ps2build generate -c ps2.yaml -o build/debug` to inspect the graph
   without compiling, or directly `ps2build build -c ps2.yaml -o build/debug --toolchain gcc`.
   Pass arguments directly without a shell, set cwd explicitly, capture both
   streams and exit code, retain raw diagnostics and verify the expected
   `<out>/bin/<target>.elf` before export. `validate` checks the compilation
   database. It does not validate YAML. Keep generated Ninja, compilation
   database, `.clangd`, objects and machine paths local. For a clean run use
   a fresh output directory. No `clean` subcommand was listed.

### Staged template

Copy [staged.yaml](../runtime/ps2/staged.yaml) as `<stage>/ps2.yaml`,
`runtime/common/{include,src}` to `<stage>/common/{include,src}` and
`runtime/ps2/{ee,iop}` to `<stage>/ps2/{ee,iop}`. Do not recursively copy the PS2 build tree.
Include all `.c`, `.h`, `.vcl` and `.inc` files in those directories. Stage the
project's `scripts/` or the runtime's default script beside them.
From the repository root after cooking the demo,
use a fresh stage to prevent stale glob matches.

```powershell
$stage = 'runtime/ps2/build/stage3'
New-Item -ItemType Directory -Force "$stage/ps2" | Out-Null
Copy-Item -Recurse -Force runtime/common "$stage/"
Copy-Item -Recurse -Force runtime/scripts "$stage/"
Copy-Item -Recurse -Force runtime/ps2/ee,runtime/ps2/iop "$stage/ps2/"
Copy-Item -Force runtime/ps2/staged.yaml "$stage/ps2.yaml"
Push-Location $stage
ps2build build --toolchain gcc -o build/gcc
ps2build validate build/gcc/compile_commands.json
if($LASTEXITCODE){exit 1}
Copy-Item -Force ../demo/GAME.PAK build/gcc/bin/
Pop-Location
```

The EE target builds `common/src/*.c`, `ps2/ee/*.c` and the VU1 program `ps2/ee/draw.vcl`, which
includes `vu_layout.h` (the addresses C and VU1 share; `tests/emulator/vu_layout.mjs` checks them).
The default template builds the `p2probe` and `p2audio` IOP modules and embeds them with `libsd.irx`,
`iomanX.irx`, `bdm.irx`, `bdmfs_fatfs.irx`, `usbd.irx`, `usbmass_bd.irx`,
`sio2man.irx`, `padman.irx`, `mcman.irx`, `mcserv.irx` and `mmceman.irx` (world tier)
(`embed_irx` takes package names; the file name may differ in case). It links
`cdvd` for disc boots.
Run or export `<stage>/build/gcc/bin/{game.elf,GAME.PAK}` together.
Recook and replace the PAK separately for content-only changes.

To force the EE reference renderer, add `defines: [P2E_EE_ONLY]` to the EE
target in a copy of the staged YAML named `ee-only.yaml` and run
`ps2build build -c ee-only.yaml --toolchain gcc -o build/ee` from the stage.
Supply the same PAK alongside `build/ee/bin/game.elf`. This still assembles
the VCL source, but transforms on the EE and sends the triangles to the GS through VIF1 DIRECT.
Both configurations use `graph`, `dma`, `pad`, `mc`, `cdvd`, `debug`, `patches` and `m` with
`-Wl,--defsym=_heap_size=524288` to bound the SDK heap. Add
`defines: [P2E_MEMSTATS=0]` to the EE target to compile out
[memory tracking](MEMORY_BUDGETS.md#runtime-memory-line).

### Feature selection for staged exports

Generate `ps2.yaml` from a fresh copy of `staged.yaml` and the **resolved**
project features on every export. [featureYaml](../tests/emulator/stage.mjs)
is the executable reference. Format 1 and 2 projects and the unmodified
template enable everything. Reject unknown names and any unresolved
`music-stream` without `audio`. Keep the normal include paths, compiler and
linker flags, debug setting and any instrumentation defines. Use one EE
`defines` array with an explicit 0 or 1 for **each** key below.

| Project feature | EE define | When disabled |
|---|---|---|
| `2d` | `P2E_FEATURE_2D` | No YAML changes beyond the define. Quads are also used by scene fades. |
| `3d` | `P2E_FEATURE_3D` | Remove `ps2/ee/*.vcl`. The C guards omit VU, VIF and mesh storage even for the EE reference renderer. |
| `audio` | `P2E_FEATURE_AUDIO` | Remove `libsd, p2audio` from EE embeds and the entire `p2audio` IOP target. Set the stream bit to 0. |
| `music-stream` | `P2E_FEATURE_MUSIC_STREAM` | If audio stays enabled, build the resident-only IOP target below. |
| `save` | `P2E_FEATURE_SAVE` | Remove `mc` from EE libraries and omit embedded `mcman, mcserv`. |
| `mmce` | `P2E_MMCE` | Remove all five MMCE-related embeds, including both embedded card drivers even with saves enabled. |

Apply all rows together. The following lists specify the resulting targets.

* **game** always compiles `ps2/ee/*.c, common/src/*.c, scripts/*.c`. Keep
  `ps2/ee/*.vcl` after the EE C glob only for 3D. Keep `libs: [graph, dma, pad,
  mc, cdvd, debug, patches, m]` with `mc` only for saves.
* Build **game.embed_irx** in template order. Start with `libsd, p2audio`
  only for audio. Always append `p2probe, iomanx, bdm, bdmfs_fatfs, usbd,
  usbmass_bd`. Only for MMCE, append `sio2man, padman`, then `mcman, mcserv`
  if saving, then `mmceman`. USB needs iomanX independently of MMCE.
* **p2probe** stays unchanged for all feature sets. Memory sampling works
  without an audio service.
* **p2audio**, only for audio, needs its **own**
  `defines: [P2E_FEATURE_MUSIC_STREAM=0]` or `=1` matching the EE target.
  Keep `imports_lst: ps2/iop/imports.inc` and `include_dirs: [ps2/iop]`.
  With streaming use the template sources and headers. Without it use
  `sources: [ps2/iop/audio.c]` and `headers: [libsd, sifcmd, threadman, sysmem]`.
  The same define gates stream-only imports in the generated IOP C file.

For example, a 2D-only export with no sound, saves or MMCE uses the following
EE fields and the unchanged probe target alone after the EE target.

```yaml
    defines: [P2E_FEATURE_2D=1, P2E_FEATURE_3D=0, P2E_FEATURE_AUDIO=0, P2E_FEATURE_MUSIC_STREAM=0, P2E_FEATURE_SAVE=0, P2E_MMCE=0]
    sources: [ps2/ee/*.c, common/src/*.c, scripts/*.c]
    libs: [graph, dma, pad, cdvd, debug, patches, m]
    embed_irx: [p2probe, iomanx, bdm, bdmfs_fatfs, usbd, usbmass_bd]
```

Card boot still loads ROM SIO2MAN and MCMAN for file reads. Without saves,
the shared save service receives a null device and returns `P2E_SAVE_NO_DEVICE`
through the normal script events. With saves and no MMCE the ROM card
services handle saves. An MMCE path fails before IOP reset if MMCE is off.
Use a clean output directory when auditing generated IRX files to avoid
counting stale outputs from a previous profile.

### Historical MMCE size comparison

On 2026-12-14, PS2Build GCC, VU1, default scripts, `debug: false`,
`P2E_PROFILE=0` and `P2E_MEMSTATS=0`, the stripped ELF was 550,848 bytes
with MMCE and 410,432 bytes without it (140,416 bytes saved). The EE size
tool reported 140,568 fewer bytes of text plus data and unchanged BSS.
The smaller build reached frame 240 with streamed music on `host:` in
private PCSX2. Real MMCE access remains untested.

### Profiles are editor inputs

There is no `profiles` key or `--profile` flag here. Materialize options for
each build in its own staged project and output directory. Suggested policies

| Profile | Target fields | Retain |
|---|---|---|
| Debug | `debug: true`, explicit `opt: -O1` | symbols, map, diagnostics |
| Profile | production optimization plus `debug: true` and instrumentation define | map, counters, build ID |
| Release | tested `opt`, `debug: false` | matching link map, hashes and manifest |

The game uses the EE default `-O2` with debug info. IOP defaults to `-Os`.
Both templates retain `game.map` in the PS2Build output directory. Keep
the unstripped ELF, map and source revision together for [EE crash
diagnostics](CRASH_DIAGNOSTICS.md). The installed GCC toolchain strips
the ELF with `debug: false`. For release symbolication, build once with
debug information and strip a separate copy of that ELF.
Serialize a map flag as **one quoted argument**
(`ldflags: ["-Wl,-Map=game.map"]`). Optional `pack: true` adds
`<name>-packed.elf` and `output_bin: true` adds a flat binary. Neither was tested.
CLI toolchain overrides `PS2BUILD_TOOLCHAIN`, then YAML, then GCC default.

### VU and IOP support

An additional disposable GCC link test in the ignored build directory completed
all ten steps with `ps2build build --toolchain gcc`. One `ee` target had
`entry.c`, `shift.vcl` and `empty.vsm`, plus `embed_irx: [idle]` referencing
an `iop` target with a minimal `_start`. Observed outputs included

- `obj/linkcheck/shift.vcl.o` from VCL and `obj/linkcheck/empty.vsm.o` from
  DVPAS. Both source types belong on `ee`. Use `.global` symbols for assembly
  and `.name shift` for VCL's `shift_CodeStart` and `shift_CodeEnd`. VCL takes
  includes and defines, not general C flags. Upload the linked code explicitly
  through VIF MPG before execution. A compiler pass proves no VU timing behavior.
- `bin/idle.irx` after the IOP relocatable link, strip and IOPFIXUP. Optional
  `imports_lst` and `exports_tab` supply module interface tables.
  BIN2C generated `generated/idle_irx.c` and `idle_irx.h`, then the EE link
  produced `bin/linkcheck.elf`. `embed_irx` also supports packaged drivers
  and `name:symbol` aliases. Embedding does not start a module. Check SIF
  initialization, buffer-load support, module result and RPC readiness.
  The game loads ROM SIO2MAN and PADMAN. Only the game’s own VU1 program
  ran in PCSX2. The scratch link test was build-only.

### MCP and sources

`ps2build mcp` exposes schema, explain, package list/search/description,
library resolution, target validation, build and install. This session used
`get_schema`, `explain`, `resolve_libs` and `validate_target`. The latter
returned `valid: true` for the T-002 probe and version v2026.11.11. The editor can
operate through the CLI without MCP.

Checked the [documentation index](https://ps2build.dev/llms.txt),
[full guide](https://ps2build.dev/llms-full.txt),
[versioned SDK API](https://api.ps2build.dev/sdk-core/v2026.11.11/),
[configuration source](https://github.com/ps2build/ps2build/blob/d71f7763301b6e271e09425f5e7090a8dd604088/internal/config/config.go)
and [source dispatch](https://github.com/ps2build/ps2build/blob/d71f7763301b6e271e09425f5e7090a8dd604088/internal/buildgraph/embed.go).
Prefer the installed release's help and schema when examples drift.
