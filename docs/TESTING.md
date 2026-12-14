# Testing

| Level | Command | Covers |
|---|---|---|
| Unit | `ctest --test-dir build -C Debug` | Cook/load round trip, determinism, OBJ and glTF/GLB import, math, ADPCM, corrupt and fuzzed PAKs, playing both platformer levels, a scripted walk through the first-person demo (collision, stairs, switch, door, hazard, goal, culling), document hierarchy, undo, autosave, scenes, GS texture limit |
| Memory safety | configure with `-DP2E_ASAN=ON`, run `p2e_tests` | Out-of-bounds in validation and loading |
| Editor visual | `p2e_editor <proj> --screenshot out.png [--select <entity name>] [--game] [--play] [--tool paint --drag x0,y0,x1,y1] [--save]` | Manual inspection of views and painting; no pixel comparison yet |
| Export | `p2e_editor <proj> --build` | Stage, PS2Build, launch |
| Emulator | `tests/emulator/*.mjs` with the private instance | Proxy isolation, scene heartbeat, VU/EE/clipping/bad-PAK cases (`cases.mjs`), 2D transforms, dense batches and replayed level changes (`platformer.mjs`); see `docs/HARDWARE_VALIDATION.md` |
| Hardware | `docs/HARDWARE_VALIDATION.md` | Pending; needs a console |

With MSVC, ASan executables need the compiler's `bin/Hostx64/x64` directory on `PATH`.

Gaps: no CI, no automated screenshot comparison between desktop and PCSX2, no benchmarks.
