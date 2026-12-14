# Continuous integration

`.github/workflows/ci.yml`. **It has never run**: the repository has not been pushed. Treat it
as untested until a first run passes.

| Job | Runners | Does |
|---|---|---|
| `desktop` | Windows, Ubuntu, macOS | Configure, build, `ctest`, `cpack`, upload the editor archive |
| `ps2` | Windows | Install PS2Build v2026.11.11, build `runtime/ps2` |
| `release` | Ubuntu, on `v*` tags | Attach the archives to a **draft** GitHub release |

Expected on the first run:

- Windows desktop: the commands are the ones used locally.
- Ubuntu and macOS desktop: the editor has never been compiled there, so failures are likely.
- `ps2`: the `PATH` lines assume PS2Build's install folder; the installer's page does not say
  how to use it in CI. `ps2build update` may fetch a newer SDK than the pinned tool.

Not in CI: PCSX2 tests (they need a BIOS, which must not be in the repository or on shared
runners) and anything on hardware. Run `tests/emulator/*.mjs` locally before a release.

A release also needs the engine license to be decided ([LICENSING.md](LICENSING.md)).
