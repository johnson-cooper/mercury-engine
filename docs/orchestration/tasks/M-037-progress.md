# M-037 report: skeletal animation, CPU reference

State: **done**, against C15. Emulator figures only; hardware validation pending.

## Commits (branch `johnson-cooper/mercury-anim`, base `7e18044`)

| Commit | Holds |
|---|---|
| `f9e9154` | Runtime, cooker, PS2 draw path, editor, host tests, version-10 fixtures |
| `9ce0574` | Loader check left out without the feature; `features.mjs` knows `skinning` |
| `3339ade` | PCSX2 check, suite step, `p2e_skin_dump`, four documents |
| `0b0d0a2` | Importer read past an animation's last key (found by ASan) |
| later | EE-only picture case in the check; this report |

## Run, with results

| Command | Result |
|---|---|
| `cmake --build build --config Release`; `ctest --test-dir build -C Release` | No warnings; 32/32 |
| `-DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF` tree, `ctest` | 29/29 after `0b0d0a2`. Editor tests are not in this tree |
| `node tests/emulator/skinning.mjs <p2cook> <editor> <p2e_skin_dump>` | PASS |
| `node tests/emulator/features.mjs <p2cook>` | PASS |
| `node tests/emulator/compare.mjs` (demo, VU1 and EE ELFs) | PASS, 14 views; VU1 and EE identical |
| `vu_layout.mjs`, `dma_fault.mjs` | PASS |
| `dialogue.c`, `enemy.c`, `combat.c` built with PS2Build GCC | No diagnostics. Built only, not run |

**Not run:** the whole of `suite.ps1` and its other steps; anything on a console.
`compare.mjs`, `vu_layout.mjs` and `dma_fault.mjs` ran on the tree after `0b0d0a2`; `features.mjs`
and the ELF sizes on the tree at `9ce0574`, and no runtime source changed after it.

## Figures (details in BENCHMARKS.md and MEMORY_BUDGETS.md)

- Console against host, same mid-blend state: positions within 0.000001 m, normals within
  0.0000004 (the check allows 0.0005 and 0.002).
- Console picture against the editor's Play view: mean difference 0.38 of 255, silhouettes 94%
  the same; the bind pose overlaps only 55%, so the pose is what matches. Screenshots looked at.
- Skinning: 1,008 vertices 1.46 ms, 4,032 4.11 ms, 12,288 12.05 ms a frame.
- Default ELF: 2,148,456 bytes before, 2,152,472 with the feature off (+400 text, same bss, no
  skinning symbol), 2,203,192 with it on (+6,960 text, +395,328 bss). Both against the base commit.

## For the coordinator

**The limits do not all fit 60 Hz.** Twelve characters of 1,008 vertices (12,096, inside both
scene limits) cost 17.5 ms and ran at 30 Hz. One 12,288-vertex mesh costs 12 ms. The limits are
enforced as C15 writes them; whether to lower them, warn, or go on to VU skinning is yours.

**Choices C15 does not make.** Change any that are wrong:

- Module bit 6 (`skinning`); 4 and 5 are saves and MMCE.
- Baked light on a skinned instance is refused: the baked colours would be of the bind pose.
- **Hide past** (cull distance) is allowed on a skinned instance; other levels of detail are not.
- A uniform static joint scale is kept by folding it into the inverse bind matrix. A different
  scale per axis, or shear, is refused.
- A skin is cooked only where an entity has a Skin component. Without one a skinned mesh draws
  its bind pose and needs no feature.
- Disabled entities' clips do not advance. A blend is at most 10 s.

**Effects on existing projects.** A format-3 project lists its features, so it cooks and builds as
before until `skinning` is turned on in **Project features**. A format-2 project and the unchanged
`staged.yaml` have every feature, and so now reserve the 386 KiB pool.

**Not covered by a test:** adding the Skin component by double-clicking an asset (choosing the mesh
in the inspector, and undo, were checked by scripted clicks); split screen, which does not exist.
`tests/fixtures/dialogue/GAME9.PAK` is replaced by `GAME10.PAK`, since that test compares bytes.
