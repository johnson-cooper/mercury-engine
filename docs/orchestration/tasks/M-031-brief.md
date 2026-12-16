# M-031 independent review of M-014 (cooked glyph atlas)

Review `835c3e8` against `cea6d30`, `tasks/M-014-brief.md`, contract C9 in
`docs/INTERFACE_CONTRACTS.md` and `tasks/M-014-progress.md`. Read AGENTS.md first. You did not
write this code.

Look hardest at:

- The PAK loader with hostile input: every font and text field before use, both full and
  streamed loading, integer overflow, atlas bounds, asset indices of the wrong type or scene.
  Try a short deterministic mutation run over a valid PAK under AddressSanitizer (MSVC).
- UTF-8 decoding and layout: truncated and overlong sequences, surrogates, a word longer than
  the wrap width, expansions at the capacity limit, stack bounds. Anything that behaves
  differently on the PS2 EE (no denormals or infinities, 32-bit pointers, unaligned access).
- Legacy bitmap text: same draw list for existing projects, including non-ASCII bytes.
- Cooker and editor: missing or damaged TTF, atlas overflow, determinism, project paths that
  escape the project.
- Whether the tests would catch removal of the checks above. Try a few one-line mutations.
- Licence text for the committed font.

Edit no engine, test or shared-record files. No emulator, PCSX2 MCP or WSL. Build with
`--parallel 1`. Commit `tasks/M-031-progress.md` with the pin, reproductions, results,
findings ranked by severity and a disposition. Report with worker_done.
