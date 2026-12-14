# Changelog

## Unreleased

- Per-worktree PCSX2 instances and port-pinning MCP proxy.
- Shared C runtime, cooked format v1 and asset cooker.
- Desktop editor: projects, hierarchy, inspector, assets, viewport with gizmos, undo/redo,
  autosave, budget panel, Build and Run.
- PS2 research, budgets and a GS/pad probe built with PS2Build.
- PS2 runtime loads `GAME.PAK` and draws textured meshes and sprites, with a VU1 path for
  fully visible meshes and EE clipping for the rest.
- Cooker, editor and Build and Run refuse scenes over the GS texture or 9 MiB PAK limit.
- `pcsx2-instance.mjs status|stop` also find emulators launched by the editor.
