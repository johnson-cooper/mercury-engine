# M-027 first-person controller update cost

Worker branch `johnson-cooper/mercury-fps-cost`, clean base `609de8e`. The brief
was introduced at `0930185`, an ancestor. Both controller and collision sources
match R-046's `49e2569`. Startup check flags this worktree and branch missing
from WORKERS.md. Shared records belong to integration.

## Baseline host measurement

`build/m027/count.ps1 base` builds a temporary GCC host harness around the
existing `tests/emulator/walkthrough.c` pad driver and a host-cooked Relay
Station PAK. Instrumentation lives only in a generated copy of fps.c. It counts
each slide/ground attempt and each query by call site, including retries, then
sums each result's visited cells and candidates. The base finished in 1,711
ticks, 3 cells collected, no respawn and one restart, as in R-046. It spent
3,422 movement sweeps, 1,667 ground rays and 3,260 clearance sweeps in 1,711
substeps. Clearance accounts for 48.8% of the sphere queries and 99,424 of
205,410 sphere candidate references. Host counts do not attribute EE time or
rule out costs from the other merged milestones.

Next optimize the query internals while preserving all clearance sweeps and
then compare the same host walkthrough and run CTest and PS2Build. No
uncommitted source changes. Host artifacts are under build/m027 and
build/Testing.

## Candidate and comparison

The host comparison swaps only fps.c and collision.c while retaining the
same current runtime, PAK and pad driver. The `fed192d` pair, the merged
baseline pair and the candidate all produce identical waypoint logs and
finish on update 1,711. The `fed192d` check confirms the added clearance
queries are from the collision follow-up. It does not assign the entire EE
regression to those queries.

| Query | Calls per 1,711 substeps, base and candidate | Calls per substep | Grid cells | Reported candidates | Static triangle tests before | Static triangle tests after |
|---|---:|---:|---:|---:|---:|---:|
| Movement sweep | 3,422 | 2.000 | 5,492 | 105,986 | 102,564 | 80,272 |
| Ground ray | 1,667 | 0.974 | 1,667 | 32,395 | 30,728 | 30,728 |
| Upward clearance sweep | 3,260 | 1.905 | 5,164 | 99,424 | 96,164 | 75,444 |

The `fed192d` pair also calls 3,422 movement sweeps and 1,667 ground rays,
and calls zero clearance sweeps. Static tests in the table count entries
to `cast_triangle` before its swept bounds rejection. Reported candidates
still count all grid references, including repeats, plus enabled boxes.
In the candidate there are 43,012 fewer triangle tests overall (18.7%).

Illustrative host query timing from `python build/m027/timing.py`, 25 runs
per version in rotating order, GCC 15.3 x86-64 and CLOCK_MONOTONIC around
each call. The median summed query time per whole walkthrough was 0.929 ms
for the `fed192d` pair, 2.610 ms for the baseline, and 1.943 ms for the
candidate. The baseline per-category medians were 1.124 ms movement,
0.498 ms ground rays and 0.997 ms clearance. The candidate medians were
0.796 ms, 0.447 ms and 0.700 ms respectively. This includes timer and
instrumentation overhead and is a host comparison only.

### Why the optimization preserves checks

Each nonlegacy cast uses a 128-byte call-local bitset to remember tested
indices below 1024. Every accepted index was validated and tested against the
same geometry, start, displacement, radius and filter earlier in that cast.
The best distance only decreases. Its AABB, plane interval and contact time
culls can reject more candidates as the interval contracts, so revisiting an
identical triangle cannot discover a newly eligible hit. Tie precedence still
compares distinct indices, and legacy casts keep their original visit order
and tie behavior. Indices outside the bitset take the original per-reference
path. The bitset is cleared for each cast.

The per-candidate bounds formulas use the same current best distance and are
recomputed only when it changes. Testing Y first cheaply rejects surfaces
above or below the swept sphere. Integer magnitude validation checks the
same binary32 endpoint and excludes all nonfinite encodings. The expanded box
slab test now runs before the closest-point calculation, which is used only
when slab entry is zero. All existing position checks in fps.c still run.

Added a four-cell duplicate fixture that checks the nearer hit, distinct
indices across bitset words, ties, reverse direction and public counts. Added
a 0.8% ramp under a static ceiling. At nominal walking speed the ramp rises
less than a millimetre per frame. The walker climbs until it meets the ceiling
and remains grounded without exceeding the existing 1 mm clearance skin,
allowing 0.1 mm for fixture arithmetic.

### Verification

- MSVC 19.44 Release, `cmake --build build --config Release --parallel 4`
  and `ctest --test-dir build -C Release --output-on-failure` with
  `P2E_BUILD_EDITOR=OFF`. Baseline 22/22 (70.53 s), candidate 22/22 (9.15 s).
  Both durations include fixture setup and test I/O. The
  editor-enabled Release build completed without warnings and full CTest
  passed **25/25 in 90.37 s**, including document, UI and compiler.
  Configured with `cmake -S . -B build -DP2E_BUILD_EDITOR=ON` and
  `FETCHCONTENT_SOURCE_DIR_*` pointing to the existing pinned json, stb,
  cgltf, SDL, ImGui, ImGuizmo and TinyCC sources. Built with
  `cmake --build build --config Release --parallel 6` and ran
  `ctest --test-dir build -C Release --output-on-failure`.
  See build/m027/editor-config.log, editor-build.log and ctest-editor.log.
- Staged the default runtime with `stageRuntime('build/m027/ps2')`
  from tests/emulator/stage.mjs, copied runtime/ps2/staged.yaml to ps2.yaml,
  and ran `ps2build build --toolchain gcc` in the stage. PS2Build
  v2026.11.11 linked `build/m027/ps2/build/bin/game.elf` without warnings.
  EE size 305,780 text, 268,316 data, 10,394,660 BSS bytes. A matching local baseline stage linked at 305,444 text bytes with the same data and BSS sizes. SHA-256 for the candidate
  `DB5E3A088E9C2E09F492C50C43925A7E603F3268FEA5435CCB1DD2F554402C96`.
- A separate GCC differential run compared 160,000 deterministic casts on the Relay Station PAK, including stationary and vertical movement. Baseline and candidate matched on results, normals, fractions and public counters. The driver is under build/m027/differential.c.
- Coordinator walkthrough and acceptance pending. Console validation
  remains pending. No emulator was started or contacted.

### Reproducing the host comparison

From the repository root, build p2cook, then create the host PAK.

```powershell
New-Item -ItemType Directory -Force build/m027 | Out-Null
build/Release/p2cook.exe new build/m027/demo "Relay Station" firstperson
build/Release/p2cook.exe cook build/m027/demo/project.p2proj build/m027/demo/GAME.PAK
```

Save the following C driver as `build/m027/main.c`. It calls the same
waypoint and pad driver as the PS2 walkthrough.

```c
#include <stdio.h>
#include <time.h>
#include "p2e/runtime.h"
extern unsigned long long counts[13], elapsed[3];
void __wrap_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __real_p2e_world_update(P2eWorld *w, float dt, const P2eInput *input)
{
    p2e_world_update(w, dt, input);
}
static unsigned char data[2 * 1024 * 1024] __attribute__((aligned(16)));
static unsigned char arena[16 * 1024 * 1024] __attribute__((aligned(16)));
int main(void)
{
    P2ePak pak;
    P2eWorld w;
    const P2eInput input = {0};
    FILE *f = fopen("build/m027/demo/GAME.PAK", "rb");
    if (!f) return 1;
    size_t n = fread(data, 1, sizeof data, f);
    fclose(f);
    if (p2e_pak_open(&pak, data, n) != P2E_OK ||
        p2e_world_init(&w, &pak, pak.header->startup_scene, arena, sizeof arena) != P2E_OK)
        return 2;
    for (unsigned i = 0; i < 5400 && w.next_scene == P2E_NONE; i++)
        __wrap_p2e_world_update(&w, 1.0f / 60.0f, &input);
    for (unsigned i = 0; i < 13; i++) printf("%llu%c", counts[i], i == 12 ? '\n' : ' ');
    for (unsigned i = 0; i < 3; i++) printf("%.6f%c", (double)elapsed[i] / 1e9, i == 2 ? '\n' : ' ');
    return w.next_scene == P2E_NONE || w.collected != 3;
}

```

Save the source instrumentation as `build/m027/instrument.py`.

```python
from pathlib import Path
import sys
out = Path('build/m027')
src = Path(sys.argv[1]).read_text()
src = src.replace('#define PITCH_LIMIT', '''
#include <time.h>
extern unsigned long long triangle_tests;
static unsigned long long now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned long long)t.tv_sec * 1000000000ull + t.tv_nsec;
}
/* attempts; sweeps/rays/clearance; cells and candidates by query type. */
unsigned long long counts[13], elapsed[3];
static P2eQueryResult counted_sphere(const P2eWorld *w, const float *start, const float *delta,
                                     float radius, unsigned mask, P2eQueryHit *hit, int clearance)
{
    const unsigned long long previous = triangle_tests, start_time = now();
    const P2eQueryResult result = p2e_query_sphere(w, start, delta, radius, mask, hit);
    elapsed[clearance ? 2 : 0] += now() - start_time;
    counts[clearance ? 3 : 1]++;
    counts[clearance ? 12 : 10] += triangle_tests - previous;
    if (result != P2E_QUERY_INVALID) {
        counts[clearance ? 8 : 4] += hit->cells;
        counts[clearance ? 9 : 5] += hit->candidates;
    }
    return result;
}
static P2eQueryResult counted_ray(const P2eWorld *w, const float *start, const float *dir,
                                   float reach, P2eQueryFilter filter, P2eQueryHit *hit)
{
    const unsigned long long previous = triangle_tests, start_time = now();
    const P2eQueryResult result = p2e_query_ray(w, start, dir, reach, filter, hit);
    elapsed[1] += now() - start_time;
    counts[2]++;
    counts[11] += triangle_tests - previous;
    if (result != P2E_QUERY_INVALID) {
        counts[6] += hit->cells;
        counts[7] += hit->candidates;
    }
    return result;
}

#define PITCH_LIMIT''')
src = src.replace('p2e_query_sphere(w, center, delta, radius, P2E_QUERY_ALL, &hit)',
                  'counted_sphere(w, center, delta, radius, P2E_QUERY_ALL, &hit, radius != p->radius)')
src = src.replace('p2e_query_ray(w, origin, down, reach, walkable, &hit)',
                  'counted_ray(w, origin, down, reach, walkable, &hit)')
src = src.replace('        slide(w, p, delta);', '        counts[0]++;\n        slide(w, p, delta);')

src = src.replace('p2e_query_sphere(w, center, delta, p->radius, P2E_QUERY_ALL, &hit)',
                  'counted_sphere(w, center, delta, p->radius, P2E_QUERY_ALL, &hit, 0)')
(out / 'fps.c').write_text(src)

```

Generate disposable sources and compile them with the host GCC. The
`fed192d` triangle counter covers sweeps only because that version handles
rays separately.

```powershell
foreach ($tag in 'fed','base','after') {
    $rev = @{fed='fed192d'; base='609de8e'; after='4b180d8'}[$tag]
    git show "${rev}:runtime/common/src/fps.c" |
        Set-Content -Encoding ascii "build/m027/$tag-fps.c"
    git show "${rev}:runtime/common/src/collision.c" |
        Set-Content -Encoding ascii "build/m027/$tag-collision.c"
    python build/m027/instrument.py "build/m027/$tag-fps.c"
    $collision = Get-Content -Raw "build/m027/$tag-collision.c"
    $function = if ($tag -eq 'fed') {'sweep_triangle'} else {'cast_triangle'}
    $collision.Replace("static void $function(",
        "unsigned long long triangle_tests;`nstatic void $function(").
        Replace('const float r = c->radius;', "const float r = c->radius;`n    triangle_tests++;") |
        Set-Content -Encoding ascii "build/m027/$tag-counted.c"
    $runtime = (Get-ChildItem runtime/common/src/*.c |
        Where-Object {$_.BaseName -notin @('collision','fps')}).FullName
    gcc -O2 -std=gnu99 -Iruntime/common/include -Iruntime/common/src build/m027/main.c `
        tests/emulator/walkthrough.c build/m027/fps.c "build/m027/$tag-counted.c" `
        $runtime runtime/scripts/default.c -lm -o "build/m027/$tag.exe"
    if ($LASTEXITCODE) { throw "host compile failed for $tag" }
    & "./build/m027/$tag.exe"
}
```

The output after the walkthrough is attempts, query calls (movement, ground,
clearance), cell and candidate totals (interleaved by category), and the three
triangle-test totals. The last line reports seconds in each category. The 25
timing rounds invoked the three resulting executables in rotating order and
took medians of both the individual categories and the per-run sum.
The reproduction snippets were extracted and rerun, producing the same counts.
The final orchestration check reports that this branch and worktree are missing from the local WORKERS.md snapshot and that the candidate code is newer than the local STATUS.md sync. Integration owns both records. Worker changes are committed.
