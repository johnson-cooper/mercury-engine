# M-023 independent collision review

I reviewed M-010 candidate `fed192db80a896bbd2c05ff78288cb52aa528159`
against base `bdd764e95f4a4825566c4f326c54adbd7b17666e`, the master
specification §6 and §14, C4, D-016, B-003 and the M-010 worker report. The
review branch started at `d0f805f`, which includes the M-008 merge.

**Request changes before integration.** The original B-003 reproductions pass
with the candidate and the diagonal query savings reproduce. A translated
moving wall still tunnels at the substep cap, a capped fall can leave the
walker stuck below the floor, and the new casts have boundary failures.

## Findings

Line references below refer to `fed192d`.

1. **P1. Box sweep can discard a real face entry at rounded zero time.**
   In `collision.c:368-400`, when `lo - radius` rounds outward and the
   sphere starts at that rounded coordinate, `ray_box` returns zero with
   an all-zero normal. `sweep_box` applies a tolerance to the squared
   separation that ignores coordinate magnitude. When that check fails,
   the expanded face is lost and only edges and vertices are considered.
   I reproduced this with a box face at x=4096, enough room in y/z to avoid
   edges, radius 0.05, start x=`4096.0f - 0.05f` (4095.949951171875),
   and displacement (1,0,0). The gap is 0.050048828125, so this is a
   real face hit at fraction 0.000048828125. The query returns MISS.
   The same failure occurs with radius 0.30. A walker starting there
   with speed 100 and radius 0.05 penetrates a 2 cm moving box wall at
   1/60 s (ends at x=4096.001953125). At 0.2 s it passes the wall and
   ends at x=4115.94970703125. The base 1/60 s endpoint is x=4095.94970703125,
   before the face. Compute the face time from a local face coordinate
   difference and retain the entering axis at zero. Add the translated
   fixture alongside the origin-centered rush.

2. **P1. A capped fall can stop with feet embedded and never ground.**
   In `fps.c:79-145,181-190`, the lower sweep sample stops with its bottom
   at surface level. Its bottom is step-height above the feet. The
   following point ray reconstructs its origin as `feet + step_height`,
   which can round below the supporting surface. With eye height 1.65,
   height 1.8, radius 0.05, step 0.30, feet y=2, rise=-60, gravity 200,
   max fall 100 and dt=0.2, both the static and moving-box floor at y=0
   left the walker at feet=-0.300000072, grounded=0, rise=-100 for both
   ticks tested. The ordinary 1/60 s drop in the same setup landed.
   Preserve a walkable blocking contact from the downward sweep for
   support or use a robust support probe that recovers the contact.
   Check the full correction against the body before committing it.
   At the normal 1/60 s step with step height zero, a walker on a moving
   box stays ungrounded for 120 ticks. The inward ray starts exactly on
   the top face, gets the same zero normal as a ray strictly inside the
   box, and is filtered out. Give a boundary entry its face normal in
   the new query and keep the legacy inside result.

3. **P1. The triangle face sweep can block clear space.**
   `sweep_triangle` uses the ray's dimensionless barycentric allowance
   for the offset face and skips rounded features as soon as that face
   accepts (`collision.c:200-215,354-365`). With triangle
   (0,0,0), (10000,0,0), (0,0,10000), radius 0.05 and vertical
   displacement (0,-2,0) from (5000.04,1,5000.04), the candidate
   reports fraction 0.475 and normal (0,1,0). The centre line stays
   about 0.0566 units from the finite triangle, so the sphere cannot
   touch it. Use a face containment test whose tolerance is bounded in
   world space and evaluate the rounded edge when outside the face.

4. **P2. New segments miss documented endpoint hits and shallow box
   entry.** In `collision.c:218-241,422-428,521-546`, triangle reach is
   compared with the normalized distance at a strict float boundary.
   Against the triangle in finding 3, the segment (3,0.2,4) to (1,0,1)
   returns MISS even though the last point is in the face and the cell
   and triangle were visited. A box covering x=[0,1], y=[-1,1],
   z=[-200,200] also returns MISS from (-1e-7,0,0) to (1e-7,0,100).
   Its nonzero x direction is treated as parallel by the legacy
   `1e-8` shortcut. The same shortcut misses a radius-0.5 sweep
   starting at `nextafterf(-0.5f,-1.0f)` with delta
   (2.38418579e-7,0,100). Clip the finite interval parametrically and
   test exact endpoints and small but nonzero motion against the new
   API. Legacy callers can retain their historical conventions.

5. **P2. Initial overlap can misclassify separating motion.**
   In `collision.c:331-352`, an offset shorter than 1e-6 is replaced
   by the face normal already turned against the incoming direction.
   Starting at (1,5e-7,1) against the y=0 triangle in finding 3 and
   sweeping (0,1,0) with radius 0.5 gives a blocking hit at zero.
   Its mirrored case also blocks. The centres are moving out of
   penetration. Use the signed side or a stably normalized closest-point
   offset and define the exactly coplanar case. A related input limit
   issue is the squared-length calculation at `collision.c:527`.
   A nonzero 1e-24 direction or segment is INVALID, a separating
   1e-24 displacement is treated as stationary, and a stationary
   1e-24-radius sphere inside a box reports MISS. Scale before squaring
   or document and enforce a consistently applied lower bound.

6. **P2. The stated cast range exceeds the precision of the grid and
   primitive calculations.** With 2-unit cells and grid origin
   (-125,-119), the correctly indexed triangle (-0.4,0,-0.4),
   (0.4,0,-0.4), (0,0,0.4) is missed on the segment between
   (-2.6e9,2.6e5,-2.88e9) and its negation. The grid also holds a
   triangle at y=3 with vertices at (-125,3,-119), (129,3,-119),
   (-125,3,135). Forcing the small triangle into each visited cell
   without touching its data yields HIT at fraction 0.49999997. The
   row-span reconstruction at `collision.c:455-476` loses cell-scale
   offsets when subtracting nearly equal large numbers. Separately,
   `pak.c:86-111,414-416` checks static vertex and moving collider
   fields for finiteness, while `closest_on_triangle` multiplies dot
   products and `face_normal` squares a cross product. With vertices
   (0,-1e12,0), (0,1e12,0), (0,0,20), a sphere at (-0.25,0,2) of radius
   0.5 returns MISS both stationary and sweeping +x. Define and enforce
   a supported numeric envelope across grid, primitive and query inputs,
   or preserve scale through the calculations. Decide and test what
   a zero-area primitive represents. A stationary or swept query on a
   collinear triangle currently skips it before testing any segment or
   point features.

7. **P2. The new tie rule also changes legacy ray normals.**
   In `collision.c:254-263,559-567`, the new API chooses boxes over
   triangles, then the lower index on exact equality. The base legacy
   ray used the last triangle encountered or last equal moving box.
   A diagonal crossing perpendicular static faces at x=0 and y=0 at
   equal distance 1.41421354 changed its legacy normal from +y to -x.
   Two moving boxes with first faces at the same planes show the
   identical change. The new API gave the expected triangle 0,
   box entity 1 and box entity 1 for the static/box tie respectively.
   The legacy header specifies nearest distance and permits a null
   normal. If observable normal compatibility is required, retain
   the old reduction order for legacy calls or explicitly document
   this tie change and test it.

The unrestricted upward ground adjustment is also a preexisting FPS
defect. A 0.2-unit box step under a ceiling bottom at y=1.8 leaves the
1.7-unit-tall player grounded with head y=1.9 at 1/60 s in both SHAs.
It is relevant to the support correction in finding 2. The three slide
passes only safeguard translations they sweep, and the ground snap
applies a separate unchecked translation.

## B-003 and preservation

An independent probe used the cooker's cube face order, the same wall
dimensions, the same player defaults and the same grid binning rule.
With radius 0.05, speed 100 and dt=1/60 s, the base ends at x=-0.0600
from x=-3 and x=-30.3726 from x=+3 after 20 inputs. The candidate stops
at x=-0.0600 and x=+0.0600. The baseline caps at 32 substeps, so the
0.052083-unit move can take a centre past a near face before overlap
correction. The correction derives direction from the side at the end
of the move. Face order can therefore affect the result. The new
continuous sweep fixes this fixture from both sides.

For the baseline 55° and 60° ramps, observed minimum feet heights were
-0.1200 and -0.0500. The candidate stayed at or above floor level and
ended grounded at 0. A directed down ray from (0.04,0.35,0) returned ramp
normals with y=0.57357645 and 0.5. With the 0.6 filter the candidate
reaches the floor at fraction 0.5 of a 0.7-unit ray in both cases.
The filter applies before the closest hit is committed.

Legacy signatures and return types are retained. The sphere push-out
body is unchanged. Legacy unit-ray, coplanar ray, strict-inside box,
miss and null-normal fixtures passed. The query header is additive
and geometry uses the existing PAK layout. The diff contains no 2D
controller or world dispatch changes. The platformer, 2D thin tile
and replay checks passed.

## Candidate-count verification

The old endpoint rectangle covers the full x/z grid for each published
diagonal. Its nested loops visit each cell once and each reference once,
so `columns * rows` and the final cell offset independently give its
precise totals. The copied MSVC Release executable printed the same
candidate counts as the worker.

| Floor and cube fixture | Old cells | New cells | Old triangle references | New triangle references |
|---|---:|---:|---:|---:|
| 21 × 21 | 441 | 61 | 2,048 | 304 |
| 128 × 128 | 16,384 | 382 | 67,156 | 1,624 |

Closed-span corner visits account for `N + 2(N - 1)` cells in these
exact diagonals. The normal-range corner, inner line and outer edge
fixtures passed. In the traversal, x bounds move monotonically with
row and the small padding adds bounded repeated span coverage per row
for ordinary coordinates. The cell loop has no duplicate cell visits
and does not allocate. Sweeps may cover the entire grid. The maximum
per cast is 16,384 cells, 131,072 static references and 64 enabled boxes.
At most 32 substeps can each run up to six sphere sweeps and a support
ray, in addition to six initial push-out calls per tick. The diagonal
counts measure ray candidate work. FPS frame cost and EE stack cost
remain to be measured during integration.

## Local commands and results

Copied the implementation worktree's built MSVC Release fixture binary
from its clean `fed192d` checkout. It has SHA-256
`B0CF4DDBF89AD3C8D17B2D2AFAD3C6C7469D92664C61ECF4D9D2AADD310BD514`.
Ran it in this worktree's ignored `build/m023` directory as follows.

```powershell
.\p2e_tests.exe collision
.\p2e_tests.exe firstperson
.\p2e_tests.exe replay
.\p2e_tests.exe platformer
```

All four runs exited zero. The focused C probe built the exact source
from both Git objects. Its local scene stubs expose only the collision
blob and sound call. The probe uses real runtime query and FPS entry
points and skips PAK loading. The probe source and raw logs are in
`build/m023/` in the review worktree.

```powershell
git archive --format=tar -o build/m023/candidate.tar fed192d runtime/common
tar -xf build/m023/candidate.tar -C build/m023/candidate
git archive --format=tar -o build/m023/base.tar bdd764e runtime/common
tar -xf build/m023/base.tar -C build/m023/base
$reviewRoot = (Resolve-Path build/m023).Path
foreach ($reviewVersion in 'candidate','base') {
    $reviewCommon = "$reviewRoot/$reviewVersion/runtime/common"
    $reviewFlags = @()
    if ($reviewVersion -eq 'base') { $reviewFlags += '-DBASE' }
    gcc -std=gnu99 -Wall -Wextra -Werror -O2 @reviewFlags "-I$reviewCommon/include" "-I$reviewCommon/src" "$reviewRoot/probe.c" "$reviewCommon/src/collision.c" "$reviewCommon/src/fps.c" -o "$reviewRoot/$reviewVersion.exe"
    & "$reviewRoot/$reviewVersion.exe"
}
git diff --check bdd764e fed192d
```

GCC 15.3.0 on Windows compiled both probes and both ran to completion.
The observed deviations are listed in the findings. The candidate diff
check passed. The pinned review branch's `node tools/orchestration/check.mjs`
flags newer worktrees and branches absent from its WORKERS.md. The
integration branch records this dispatch. Shared records belong to the
coordinator. Verification was limited to host fixtures and the direct
probes. PS2Build, emulator and retail hardware validation were outside
this dispatch.

Next step is to return the review to the coordinator for a candidate
revision and targeted regression checks before acceptance.
