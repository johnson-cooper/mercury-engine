# Reference research

- [PS2 references](research/ps2-references.md): PS2Build, PS2SDK, gsKit, ps2gl, Tyra, tyraX,
  the owner's ports, hardware sources.
- [Editor and engine references](research/editor-references.md).

## Conclusions

1. tyraX already offers much of the specified vision on a different toolchain. This project
   differs by PS2Build as the only native build, a shared cooked-data runtime for preview and
   console, and hardware budgets as a first-class feature. Its GS-like viewport and
   merge-friendly scene files are worth following.
2. No existing engine is a clean base under the PS2Build requirement. Use SDK libraries and
   write a narrow backend.
3. GPL references (including the owner's ports) inform design only.
