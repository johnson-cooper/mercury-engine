# Optional Lua layer: measurement and decision (2026-12-14)

The specification asks for native C/C++ gameplay and an evaluation of Lua as an optional layer
(section 14). **Decision: Lua is not included.** Native C scripts are the only scripting layer.

## What was measured

Lua 5.4.8 (commit `6e22fedb74cf0c9b6656e9fce8b7331db847c605`, MIT licence), cloned outside the
repository and not copied into it. Built with PS2Build GCC for the EE with `LUA_32BITS` (32-bit
integers and floats), libraries base, math, table and string. Run in this worktree's private
PCSX2 instance. **These are emulator numbers, not console numbers.**

The workload is one update per object: read a position through a C binding, call `sin`, write the
position through a second binding. 1,000 objects, averaged over 120 frames, against the same
arithmetic in C.

| Figure | Result |
|---|---|
| Extra code and data in the ELF | 225 KiB of loaded sections, 8 KiB of BSS |
| Heap: empty state / with libraries / with the script loaded | 2.8 / 6.8 / 7.9 KiB |
| Heap peak during the run | 8.6 KiB |
| 1,000 updates in Lua | 7.52 ms a frame |
| 1,000 updates in C | 0.83 ms a frame |
| 1,000 Lua updates with a per-call instruction limit (`lua_sethook`) | 10.30 ms a frame |
| Full garbage collection of this small heap | 43 us |

## Reading it

- Memory is not the obstacle: the interpreter fits easily in the 2 MiB budgeted for physics and
  scripting.
- Time is: about 7.5 us per object per frame, nine times C, and about 10 us with the instruction
  limit the specification requires ("prevent ... excessively expensive update loops"). One
  hundred scripted objects would cost about 1 ms of a 16.7 ms frame.
- A second language means a second set of bindings to keep identical on the desktop and the PS2,
  its own error handling and its own tests.

Native scripts already give the required lifecycle, run identically in the editor preview and on
the console, and compile with the toolchain the build needs anyway.

## When to look again

If users need scripts that change without a compiler (modding, or editing on the console), Lua is
a reasonable layer for low-frequency logic: menus, dialogue, triggers and cut scenes, not
per-object updates. It would bind to the same `p2e/game.h` calls and be optional in the build.
Unmeasured then: GC pauses with a large heap, and everything on a physical console.
