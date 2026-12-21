# Continuous integration

`.github/workflows/ci.yml`. It runs on every push; see the Actions tab for results.

| Job | Runners | Does |
|---|---|---|
| `gate` | Ubuntu | Skips duplicate branch runs when a `v*` tag already points to the exact same commit |
| `website` | Ubuntu | Builds and checks the documentation website (`tests/website_check.py`) |
| `desktop` | Windows, Ubuntu, macOS | Configure, build, `ctest`, `cpack`, upload the editor archive |
| `sanitizers` | Ubuntu | AddressSanitizer, UBSan and LeakSanitizer: tests, then a long editor session |
| `ps2` | Windows | Install PS2Build v2026.11.11, build and strip `runtime/ps2` |
| `release` | Ubuntu, on `v*` tags | Attach the archives and TinyCC's source to a **draft** GitHub release |

Notes:

- For releases, push the branch and version tag atomically (`git push --atomic origin <branch>:main vX.Y.Z`):
  `gate` skips the redundant branch CI run on that commit so the full 3-OS + sanitizer + PS2 + website
  suite runs **once** on the tag before cutting the draft release. Regular pushes to `main` (without a
  `v*` tag on the same commit) and pull requests still run the full suite.

- macOS is compiled here and nowhere else.
- The `compiler` test compiles the sample scripts and C extensions with the compiler the editor
  uses. It is the only check of TinyCC on Linux and of Apple's `cc` path.
- `ps2`: the `PATH` lines assume PS2Build's install folder; the installer's page does not say
  how to use it in CI. `ps2build update` may fetch a newer SDK than the pinned tool.
- `tests/lsan.supp` hides allocations that system graphics and desktop libraries keep until
  exit. Do not add the engine's own frames to it.

Not in CI: PCSX2 tests (they need a BIOS, which must not be in the repository or on shared
runners) and anything on hardware. Run `tests/emulator/*.mjs` locally before a release.

The release job only makes a draft: check the archives, write the notes, then publish it.
