# M-064 progress

Base `1fd6086`. Startup `node tools/orchestration/check.mjs` reports that the coordinator's WORKERS.md lacks this branch and worktree. Shared records are coordinator-owned.

Proposed C26 uses the schema-2 header and version-independent recovery. PAK 14 entity flag bits opt into snapshots and hold the cook-authored state layout version. Existing PAKs and project files default to opt-out. Mercury's runtime spawn API activates an authored disabled tagged pool slot, so a spawn record will identify the tag and stable slot rather than a live handle. Separate bounded records hold authored snapshots, script state, and active saved pool slots.

Next implement the record codec, PAK authoring and budget, then add host and private emulator coverage. No test evidence yet.
