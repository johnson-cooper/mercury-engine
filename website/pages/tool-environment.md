# Tool paths and environment variables

Use these overrides when the editor or cooker cannot find a tool in its normal location.
Most users can select tools in the editor.

## 1. Find the tool in the setup assistant

Open **Help > Set up tools...** and check which tool is missing. Use **Build > Set PCSX2
executable...** for PCSX2.

## 2. Choose an override if needed

| Variable | Meaning |
|---|---|
| `P2E_PS2BUILD` | Path to the PS2Build executable. |
| `P2E_PCSX2` | Path to the PCSX2 executable used for builds. |
| `P2E_ENGINE_ROOT` | Override the engine source root used when staging a PS2 build. |
| `MERCURY_CC` | GCC-style C compiler for native behaviours. |
| `MERCURY_PYTHON` | Python executable for applicable editor extensions. |
| `MERCURY_SETTINGS` | Override the editor settings directory. |
| `PS2BUILD_INSTALL_DIR` | Additional location searched by the cooker when collecting SDK notices. |

Restart the editor from an environment containing the setting. Reopen tool setup to check the
resolved executable.

## Common mistakes

An environment variable set in a terminal affects programs launched from that terminal.
An editor already open from the desktop keeps its original environment.

## Next

[Build system](build-system.html) and [tool setup](getting-started.html#2-set-up-ps2build).
