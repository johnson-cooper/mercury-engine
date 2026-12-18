# Open the benchmark scenes

Create **Benchmark scenes (to measure)**. Start with the baseline cube before measuring a more complex scene.

## Steps

1. Open the generated project and inspect the startup scene. Its baseline has one cube.
2. Inspect the other scenes separately. Use **Scene > Make this the startup scene** for the scenario you intend to start in the emulator.
3. With PS2Build and PCSX2 configured, use **Build and Run** and read **PS2 Budget > Profiler**. Record the scene, emulator setup and whether any frames ran late.

## Common mistakes

Keep a baseline from the same environment and scenario before comparing changes. Desktop Play uses a different renderer.

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated, cooked and budget-checked the benchmark template startup scene, and captured the first frames of benchmark in the installed editor's Play mode. Interactive edits remain to be rerun. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Budget walkthrough](check-budgets.html)
