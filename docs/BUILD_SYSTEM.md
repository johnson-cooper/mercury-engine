# Native build and export

The PS2 target uses PS2Build only. The desktop build and cooker may use CMake.
The smallest working input is [runtime/ps2/ps2.yaml](../runtime/ps2/ps2.yaml).
It builds a self-contained C probe. It does not read a PAK.

## Reproduce the proof

From the repository root in PowerShell, with PS2Build installed and on PATH, run

```powershell
ps2build version
ps2build explain --section target_types
ps2build schema
Push-Location runtime/ps2
ps2build build --toolchain gcc
ps2build validate build/compile_commands.json
Pop-Location
```

On Windows x64 the first build emitted

```text
ninja: Entering directory `build'
[1/2] CC(ee) obj/heartbeat/ee/main.o
[2/2] LINK(ee) bin/heartbeat.elf
```

Validation reported `build/compile_commands.json: 1 entries OK`. A repeated
build reported `ninja: no work to do.` The GCC ELF is at
`runtime/ps2/build/bin/heartbeat.elf`. See [runtime evidence](HARDWARE_VALIDATION.md).

Tested install from `ps2build version` on 2026-12-13

| Component | Version |
|---|---|
| ps2build and sdk-core | v2026.11.11 |
| sdk-world | v2026.11.05 |
| toolchain, tools, vcl, cmake | v2026.11.04 |
| llvm-toolchain | v1.0.0 |
| ninja | v1.13.2 |
| srxfixup | v2026.09.05 |

EE GCC identified itself as 15.3.1 20260823. A second build from `runtime/ps2`
with `ps2build build --toolchain llvm -o build/llvm` linked successfully.
Clang warned that zlib was unavailable for debug compression. The output was
709,024 bytes versus GCC's 903,788. Debug sections and runtime libraries differ.
These file sizes say little about speed. Only the GCC probe ran in PCSX2.
Choose GCC for this baseline. Test compiler changes independently, especially
float folding, scheduling and optimization, on console before changing defaults.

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
`runtime/ps2/ee` to `<stage>/ps2/ee`. Do not recursively copy the PS2 build tree.
These commands reproduced the layout in a fresh ignored directory from the
repository root with common code at c4bb7d3.

```powershell
$stage = 'runtime/ps2/build/stage'
New-Item -ItemType Directory -Force "$stage/ps2" | Out-Null
Copy-Item -Recurse -Force runtime/common "$stage/"
Copy-Item -Recurse -Force runtime/ps2/ee "$stage/ps2/"
Copy-Item -Force runtime/ps2/staged.yaml "$stage/ps2.yaml"
Push-Location $stage
ps2build build --toolchain gcc -o build/gcc
ps2build validate build/gcc/compile_commands.json
ps2build build --toolchain llvm -o build/llvm
Pop-Location
```

Both builds compiled four translation units and linked `bin/game.elf` under
their respective output directories. GCC validation reported four entries OK.
LLVM emitted the same debug compression warning. This is a **build integration
probe**. The entry point still draws the rectangle and ignores GAME.PAK.
Unreferenced common functions can be discarded. A separate link-only test
at 2315706 referenced the PAK reader and world functions, and both compilers
retained `p2e_pak_open`, `p2e_world_update` and `p2e_world_draw` in the ELF.

### Profiles are editor inputs

There is no `profiles` key or `--profile` flag here. Materialize options for
each build in its own staged project and output directory. Suggested policies

| Profile | Target fields | Retain |
|---|---|---|
| Debug | `debug: true`, explicit `opt: -O1` | symbols, map, diagnostics |
| Profile | production optimization plus `debug: true` and instrumentation define | map, counters, build ID |
| Release | tested `opt`, `debug: false` | matching link map, hashes and manifest |

The proof uses the EE default `-O2` with debug info. IOP defaults to `-Os`.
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
  The heartbeat uses ROM modules only. No scratch module or microcode was run.

### MCP and sources

`ps2build mcp` exposes schema, explain, package list/search/description,
library resolution, target validation, build and install. This session used
`get_schema`, `explain`, `resolve_libs` and `validate_target`. The latter
returned `valid: true` for the proof and version v2026.11.11. The editor can
operate through the CLI without MCP.

Checked the [documentation index](https://ps2build.dev/llms.txt),
[full guide](https://ps2build.dev/llms-full.txt),
[versioned SDK API](https://api.ps2build.dev/sdk-core/v2026.11.11/),
[configuration source](https://github.com/ps2build/ps2build/blob/d71f7763301b6e271e09425f5e7090a8dd604088/internal/config/config.go)
and [source dispatch](https://github.com/ps2build/ps2build/blob/d71f7763301b6e271e09425f5e7090a8dd604088/internal/buildgraph/embed.go).
Prefer the installed release's help and schema when examples drift.
