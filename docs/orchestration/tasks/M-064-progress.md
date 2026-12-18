# M-064 progress

Base `1fd6086`. Startup `node tools/orchestration/check.mjs` reports that the coordinator's WORKERS.md lacks this branch and worktree. Shared records are coordinator-owned.

Proposed C26 uses the schema-2 header and version-independent recovery. PAK 14 entity flag bits opt into snapshots and hold the cook-authored state layout version. Existing PAKs and project files default to opt-out. Mercury's runtime spawn API activates an authored disabled tagged pool slot, so a spawn record will identify the tag and stable slot rather than a live handle. Separate bounded records hold authored snapshots, script state, and active saved pool slots.

Next implement the record codec, PAK authoring and budget, then add host and private emulator coverage. No test evidence yet.

The codec, Inspector fields, budget, card preflight, lantern fireflies and coverage are implemented. Proposed C26 details: little-endian record types 4 (authored entities, 52 bytes), 5 (state, 80 bytes), 6 (active tagged pool slots, 56 bytes). Scene ID is shared in the header. Each transform entry holds stable entity ID, position, quaternion, two motion scalars, health/max and flags; pool entries append the tag hash. State entries hold stable entity ID, behaviour hash, authored layout version and 64 state bytes. Limits are 64/32/32. Cap 9,600 bytes (10 clusters per maximum copy). Schema 2 retains its unknown-record and 2,048-byte rules; schema 3 rejects unknown records. Existing scene binary layouts remain PAK 14.

MSVC Release output is build/logs/release.log. Targeted cold PCSX2 run output will be runtime/ps2/build/m064-snapshot (with console output redirected to build/logs/pcsx2-snapshot.log). Before launching verify E: remains above 4 GiB and the private ini has EthEnable false. ASan and CTest remain pending.

The initial host build stopped during the Codex service interruption. The coordinator has directed single-job builds. The Release build stays under build and the ASan build is configured in D:/development/mercury-m064/asan because E: has little headroom. The private PCSX2 copy is reached through this worktree's .emu junction, physically on D:, with ports 21550 and 28050 and EthEnable false. The targeted snapshot output moves to D:/development/mercury-m064/snapshot, with its transcript in build/logs/pcsx2-snapshot.log. Build the fixture with PS2Build generate and its Ninja backend at -j1 using P2E_SAVE_NINJA.

The first MSVC build was interrupted by the host. The single-job p2cook build then passed without MSVC warnings in build/logs/host-core.log. I stopped its subsequent test target before it could exhaust E: headroom. A fresh editor-enabled MSVC Release build runs on D: with cmake --build D:/development/mercury-m064/release --config Release --parallel 1, transcript D:/development/mercury-m064/release.log. ASan follows serially.

Targeted PS2 evidence (D:/development/mercury-m064/snapshot-r3, transcript build/logs/pcsx2-snapshot-r3.log): ran node tests/emulator/saves.mjs <absolute p2cook.exe> snapshot with P2E_SAVE_RUN pointing to that folder and P2E_SAVE_NINJA pointing to the SDK's ninja.exe. PS2Build generate and its Ninja -j1 build linked 73 steps. The private PCSX2 instance needed D3D11 after the source software renderer failed to allocate its D3D12 texture stream. Its fresh boot saved successfully and flushed a 492-byte schema-3 copy. Its cold restart logged successful load and restored position 444, state 386, pool position 555 and health 21. The Node harness hit VirtualAlloc on the second boot and did not exit cleanly. I stopped the private instance, preserved both guest logs and the card copy, and independently asserted both boots, the flush, byte size, schema and CRC via Node. The first write transaction spanned 468.8 ms in the emulator log from the save request print to the success print. The EE timing window reported 539,737 us combined for the startup slot probe and save service, including readback. This is emulator evidence. Retail card performance and console validation remain pending.

The capacity fixture now verifies the P2E_EVENT_SAVED result delivered to scripts as well as the return status and absence of a write. The inspector uses a bounded integer field for editing state layout versions. A prefab update retains an instance version when the behaviour stays the same and inherits the prefab version when a different behaviour replaces it.

## Final report (Claude takeover, 2026-12-18)

Commits after the Codex work: round-trip test covers the new `saved`/`savedStateVersion` Entity fields; the schema-3 CRC check in `test_gameplay.cpp` now compares against the test's own bitwise zlib CRC (the schema byte is covered, so the old constant changed).

### Proposed C26 (for the coordinator to merge into INTERFACE_CONTRACTS.md)
Save schema 3: schema-2 header, same two-copy alternating write, readback verification and newer-version rule. Little-endian records after the existing ones: type 4 authored entity snapshots (52 bytes each: stable entity ID, position, quaternion, two motion scalars, health/max, flags), type 5 script state (80 bytes: entity ID, behaviour hash, authored layout version, 64 state bytes), type 6 active tagged pool slots (56 bytes: type 4 layout plus tag hash). Scene ID is in the header. Limits 64 / 32 / 32; over capacity gives an explicit `P2E_EVENT_SAVED` failure and no write. A state record whose layout version or behaviour hash differs is rejected, not restored. Schema 1 and 2 saves load unchanged (schema 2 still skips unknown records and keeps its 2,048-byte rule); schema 3 rejects unknown or inconsistent records. Cap 9,600 bytes (10 clusters per maximum copy). Handles are never saved. Opt-in flags live in PAK 14 entity flag bits (no PAK version bump).

### Commands and results
- `cmake --build D:/development/mercury-m064/release --config Release --parallel 2` (Windows CMake, `C:\Program Files\CMake\bin`): exit 0, no errors or warnings (release5.log).
- `ctest -C Release --parallel 2` in that folder: 54/54 passed.
- ASan (`D:/development/mercury-m064/asan`, Debug, target `p2e_tests`; needs `...\MSVC\14.44.35207\bin\Hostx64\x64` on PATH for `clang_rt.asan_dynamic-x86_64.dll`): `ctest -R core\.` 27 passed, no ASan reports; core.arena/rpg/racing not run (their executables were not built there). `core.gameplay` (holds the save tests) passed under ASan.
- PCSX2 targeted check from the earlier commit: see the r3 paragraph above (cold restart restored position/state/pool/health; 492-byte schema-3 copy; first write 468.8 ms emulator log, 539,737 us EE window including readback). Emulator only; not hardware.

### Not proven
- The PCSX2 check was not re-run after the last fixture edits (capacity-event check in `tests/emulator/saves`); that check is host-tested in `test_gameplay.cpp` only.
- Retail card timing, hardware validation: pending. Node harness hit VirtualAlloc on the second boot (assertions were made independently).
- ASan not run on the arena/rpg/racing suites. Editor Inspector/budget UI built but not clicked through.
