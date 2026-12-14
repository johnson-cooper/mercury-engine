# Licensing

## Engine license: undecided (needs the owner's decision)

No `LICENSE` file yet. Recommendation: **MIT** or **Apache-2.0**, so that exported games carry
no copyleft obligations. Apache-2.0 adds a patent grant and requires keeping notices.

## Policy

- Permissive dependencies only in the editor, cooker and runtime.
- GPL and LGPL code is studied, never copied. This includes the owner's own reference ports
  (GPL-2.0/3.0, some derived from third-party code), Blender, UPBGE and ps2gl. Reusing the
  owner's own code would need the owner to confirm sole authorship and relicense it.
- No code from a reference is copied without recording repository, commit, license and file.
  So far **no reference code has been copied**.
- No BIOS, commercial assets or Sony SDK material in the repository. `.emu/` (which holds a
  BIOS copy) is git-ignored.

Dependencies and versions: [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md). Reference
license findings: [research/ps2-references.md](research/ps2-references.md) and
[research/editor-references.md](research/editor-references.md).

The exported ELF links PS2Build SDK components (PS2SDK under AFL-2.0). Exports must ship the
required notices; generating that file is not implemented.

### PS2 audio

Checked in the installed PS2Build suite (sdk-core v2026.11.11, `package.yaml` of each
package). Details: [AUDIO.md](AUDIO.md).

| Component | License | Use |
|---|---|---|
| PS2SDK `libsd.irx` (`core/libsd`, SHA-256 `9f3f53e1c2ce041f…`) | AFL-2.0 | Embedded in the ELF, unmodified |
| PS2SDK `libpatches` (`core/patches`) | AFL-2.0 | Linked into the ELF |
| `p2audio.irx` (`runtime/ps2/iop`) | This engine | Embedded in the ELF |
| `audsrv` (`world/audsrv`) | LGPL-2.0 | **Not used** |
| `rom0:LIBSD` | Console ROM | **Not used** |

The development-only PCSX2 tooling patches a **local copy** of a GPL emulator build. Nothing
from PCSX2 is stored or distributed by this repository.
