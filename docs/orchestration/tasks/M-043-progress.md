# M-043 report: models with several textures (C19)

Branch `johnson-cooper/mercury-materials`, base `3c2ed03`. Complete; nothing uncommitted.

## Commits
- `f3b3c44` cooker, import, format setting, budget report, editor, CTest `core.atlas`.
- `9aee49c` PCSX2 check `tests/emulator/atlas.mjs`, added to `suite.ps1`.
- `011bccc` docs, and a small tidy of the glTF checks.
- The commit holding this report.

## Results
- `cmake --build build --config Release`: no warnings. `ctest --test-dir build -C Release`: 34/34.
- ASan (`cmake -S . -B build-asan -DP2E_ASAN=ON`, Debug, with the editor), `ctest`: 34/34, no
  AddressSanitizer reports. The link step prints MSVC's `LNK4300` (incremental link ignored for
  ASan objects).
- Byte for byte: the seven templates (default, platformer, firstperson, gameplay, benchmark,
  arena, rpg) cooked with the `3c2ed03` `p2cook` and the new one give identical PAKs. Golden
  fixtures unchanged, `golden` and `headless` pass. `runtime/**` unchanged.
- PCSX2, private instance, emulator figures:
  - `atlas.mjs` (rgba32 and indexed8): preview/console mean 1.37, over24 1.80%; panel patches
    within 1.6 of 255.
  - `compare.mjs` with VU1 and EE builds: 14 viewpoints pass, VU1 and EE identical.
  - `compare.mjs --menu` and `indexed.mjs`: pass.
- Editor, by `--screenshot`: Scene view shows the atlas; double-clicking the model onto a
  checker-textured renderer switches to the model's textures and one Undo restores both. The
  asset list's format menu was screenshotted from a temporary build that forced it open (the
  command line cannot right-click); that line was reverted.

## Where C19 was silent or could not work: what was done
1. **Border inside the cell.** A cell is a power of two including its 1-texel border; the image
   is box filtered into the rest. With the border outside, two 256x256 images would not fit
   512x512. Cost: every image is resampled 2 texels smaller each way.
2. **Over budget.** "Counts like any texture" and "no project that builds now stops building"
   conflict when an atlas overflows GS memory or the PAK. If leaving atlases out (largest first)
   gives a build without blockers, that is the result, with a warning naming the model; a project
   blocked anyway keeps its atlases and blockers. So an atlas alone never produces the GS blocker.
3. **Levels of detail** are mapped into the main model's atlas (matching images by content,
   untextured parts to the white cell). If one cannot be, the instance is cooked without texture.
4. The atlas PAK entry carries the **model's asset ID**, so the budget window's format combo and
   "Use auto format" apply to it. Mesh copies have derived IDs.
5. **Editor:** assigning a model with several textures replaces the built-in checker with None.
   A new renderer holds the checker, which would otherwise count as a chosen texture.
6. **Import** did not copy the external images of such a model. It now does; on a name clash with
   different content the model gets its own folder under `assets/`. A model imported earlier with
   external images warns until imported again.
7. The default format is `rgba32`, as for textures. UVs within 1/1024 of 0..1 are not tiling.

## Also changed
- `CookCache` is now a struct with `clear()`, as it also keeps what was read of these models.
- `encodePng`, `resample` and `difference` moved from `compare.mjs` to `picture.mjs`.

## Not done
- The full emulator suite (as briefed), and so not `skinning.mjs` or `anim.mjs`. A skinned model
  drawn from an atlas is tested on the host only (same skin blob and vertex positions).
- No Linux build. No hardware run.
- README, CHANGELOG, website and shared records are the coordinator's.
