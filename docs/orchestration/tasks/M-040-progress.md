# M-040 progress: animation events, sockets, root motion (C18)

State: **in progress**.

## Done
- Runtime (events, sockets, root motion, loader checks), cooker, project format, PAK 11 and its
  fixtures. MSVC Release without warnings; CTest 32/32 (existing tests).

## Next
- CTest for each C18 rule; editor UI; PCSX2 check; documents; ASan; ELF sizes; emulator suite.

## Uncommitted
- Nothing after each commit.

## How to check
`cmake --build build --config Release`, `ctest --test-dir build -C Release`,
`python tests/fixtures/inspect_pak11.py`.
