# M-040 progress: animation events, sockets, root motion (C18)

State: **emulator suite running** on the finished code.

## Done
- Runtime, cooker, project format, PAK 11 and fixtures; CTest area `animation`; editor; PCSX2 check
  `tests/emulator/anim.mjs` (suite step `animation`); documents; MSVC Release without warnings,
  CTest 33/33, ASan 30/30; ELF sizes (in `MEMORY_BUDGETS.md`).

## Next
- Full suite, output in `runtime/ps2/build/suite-m040`; then the final report here.

## How to check
`cmake --build build --config Release`, `ctest --test-dir build -C Release`, then
`tests/emulator/suite.ps1 -OutDir <new folder>` with the private instance set up and stopped.
