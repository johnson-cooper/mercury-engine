# Parallel PCSX2 instances

Windows only for now. Development tooling; engine users do not need MCP.

## Why this exists (measured on 2026-12-13)

- The PCSX2-MCP build (`pcsx2-qt.exe`, SHA-256 `bbf1ac83161c8077…`) passes its DebugServer
  port 21512 as a hardcoded immediate. No setting, environment variable or argument changes it.
- Its DebugServer sets `SO_REUSEADDR`. On Windows a second instance binds 21512 without any
  error, so clients reach an arbitrary instance. Two instances of another project were seen
  sharing 21512 this way.
- The MCP server has no port environment variable or CLI argument. Ports are only
  `pcsx2_connect` arguments, defaulting to 21512 (DebugServer) and 28011 (PINE).
- There is no GDB server in this build. PINE is TCP on Windows, set by `[EmuCore] PINESlot`.
- There is no `-cfgpath`. Isolation is by a separate portable folder.

## What `setup` does

Copies the emulator runtime (~276 MB) into `<worktree>/.emu/pcsx2` (git-ignored) with its own
INI, BIOS/NVRAM copy, memory cards, save states, logs and cache; patches the DebugServer port
in that copy (refuses unrecognised builds); sets a unique PINE slot; records
`.emu/instance.json`. The source install is only read.

It turns the emulated Ethernet adapter off (`[DEV9/Eth] EthEnable`), whatever the source install
has: with it on, the `sectors` check saw one late frame reading from a disc (M-048, R-071). The
network checks turn it on for their own runs and restore the file, and `suite.ps1` turns it off
before it starts.

Slot `n` gives DebugServer `21520+n` and PINE `28020+n`. Slots are shared between worktrees
through `<git-common-dir>/ps2engine-emulator-slots.json`.

## Commands (run from any worktree root)

```text
node tools/emulator/pcsx2-instance.mjs setup            # once per worktree; --force to rebuild
node tools/emulator/pcsx2-instance.mjs launch --elf path\to\game.elf
node tools/emulator/pcsx2-instance.mjs launch --bios    # smoke test
node tools/emulator/pcsx2-instance.mjs status
node tools/emulator/pcsx2-instance.mjs stop             # only kills our own copy, however it was launched
node tests/emulator/proxy_smoke.mjs                     # while launched
```

Overrides: `PCSX2_SOURCE_DIR` (emulator folder), `PCSX2_MCP_SERVER` (`dist/index.js`).
Without them the server path is read from the Claude desktop or Codex MCP configuration.

## MCP configuration (committed, identical in every worktree)

| Client | File | Server name |
|---|---|---|
| Claude Code | `.mcp.json` | `pcsx2-engine` |
| Codex | `.codex/config.toml` (trusted project) | `pcsx2`, overrides the global one |

`.claude/settings.json` denies `mcp__pcsx2`, so Claude sessions in this repo cannot use the
unproxied server that Orca and the desktop app register globally. Claude Code may ask once to
approve the project server, and reads it only at session start. Orca's own MCP settings are
not changed.

`tools/emulator/mcp-proxy.mjs` forces this worktree's ports into every `pcsx2_connect` and
refuses when the instance is not running or a port is shared.

## Limits

- Other projects still on the shared default install can collide with each other. This
  tooling only keeps this repository out of that.
- Gamepad input and audio devices are shared by all instances.
