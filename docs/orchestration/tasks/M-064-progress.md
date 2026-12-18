# M-064 progress

Base `1fd6086`. Startup `node tools/orchestration/check.mjs` reports that the coordinator's WORKERS.md lacks this branch and worktree. Shared records are coordinator-owned.

Proposed C26 uses the schema-2 header and version-independent recovery. PAK 14 entity flag bits opt into snapshots and hold the cook-authored state layout version. Existing PAKs and project files default to opt-out. Mercury's runtime spawn API activates an authored disabled tagged pool slot, so a spawn record will identify the tag and stable slot rather than a live handle. Separate bounded records hold authored snapshots, script state, and active saved pool slots.

Next implement the record codec, PAK authoring and budget, then add host and private emulator coverage. No test evidence yet.

The codec, Inspector fields, budget, card preflight, lantern fireflies and coverage are implemented. Proposed C26 details: little-endian record types 4 (authored entities, 52 bytes), 5 (state, 80 bytes), 6 (active tagged pool slots, 56 bytes). Scene ID is shared in the header. Each transform entry holds stable entity ID, position, quaternion, two motion scalars, health/max and flags; pool entries append the tag hash. State entries hold stable entity ID, behaviour hash, authored layout version and 64 state bytes. Limits are 64/32/32. Cap 9,600 bytes (10 clusters per maximum copy). Schema 2 retains its unknown-record and 2,048-byte rules; schema 3 rejects unknown records. Existing scene binary layouts remain PAK 14.

MSVC Release output is build/logs/release.log. Targeted cold PCSX2 run output will be runtime/ps2/build/m064-snapshot (with console output redirected to build/logs/pcsx2-snapshot.log). Before launching verify E: remains above 4 GiB and the private ini has EthEnable false. ASan and CTest remain pending.

The initial host build stopped during the Codex service interruption. The coordinator has directed single-job builds. The Release build stays under build and the ASan build is configured in D:/development/mercury-m064/asan because E: has little headroom. The private PCSX2 copy is reached through this worktree's .emu junction, physically on D:, with ports 21550 and 28050 and EthEnable false. The targeted snapshot output moves to D:/development/mercury-m064/snapshot, with its transcript in build/logs/pcsx2-snapshot.log. Build the fixture with PS2Build generate and its Ninja backend at -j1 using P2E_SAVE_NINJA.
