# Retail PS2 target

The following are **nominal limits**, checked against the public
[PS2tek memory map](https://psi-rockin.github.io/ps2tek/#memorymap),
[EE architecture](https://psi-rockin.github.io/ps2tek/#eearchitecture) and
[VU description](https://psi-rockin.github.io/ps2tek/#vu). Source labels
KB and MB refer to binary address ranges here. No console measurements were taken.

| Domain | Retail planning limit | Check or consequence |
|---|---:|---|
| EE main RAM | 32 MiB | 0x00000000 through 0x01ffffff, first MiB reserved, cache aliases share physical RAM |
| GS eDRAM | 4 MiB | 1,048,576 32-bit words, 512 pages, shared by color, depth, CLUTs and textures |
| IOP RAM | 2 MiB | EE window at 0x1c000000, also holds the IOP kernel, IRX and driver buffers |
| SPU2 work RAM | 2 MiB | Samples, streaming space and effects share the same capacity |
| EE scratchpad | 16 KiB | 0x70000000, 1,024 quadwords, explicit lifetime and DMA ownership |
| VU0 data | 4 KiB | 0x11004000, 256 quadwords |
| VU0 micro | 4 KiB | 0x11000000, 512 instruction pairs |
| VU1 data | 16 KiB | 0x1100c000, 1,024 quadwords |
| VU1 micro | 16 KiB | 0x11008000, 2,048 instruction pairs |
| EE clock | 294.912 MHz nominal | Timing reference, not an instruction throughput guarantee |

The section 7 values agree with this baseline. [Copetti's component analysis](https://www.copetti.org/writings/consoles/playstation-2/)
corroborates SPU2 and describes later Deckard hardware with additional physical
RAM. Keep the 2 MiB IOP budget across models. [PS2SDK graph_vram.h](https://github.com/ps2dev/ps2sdk/blob/f59ffda0353e847c113978693cf4bce13bf6c22b/ee/graph/include/graph_vram.h)
defines the GS limit and alignments, [libspu2](https://github.com/ps2dev/ps2sdk/blob/f59ffda0353e847c113978693cf4bce13bf6c22b/iop/sound/libspu2/src/s_m_wsa.c)
bounds sound RAM at 0x200000, and [timer.h](https://github.com/ps2dev/ps2sdk/blob/f59ffda0353e847c113978693cf4bce13bf6c22b/ee/kernel/include/timer.h)
uses a 147,456,000 Hz bus clock. These are public engineering references and
SDK implementation checks. Model-specific oscillator variation is unverified.

## Programming implications

- The R5900 supports 128-bit transfers and packed operations. The proof ELF
  is little-endian ELF32. Serialize explicit-width fields. EE scalar floats
  and VU arithmetic differ from desktop IEEE behavior at exceptional inputs,
  truncation and tiny values. Reject invalid bit patterns on input, guard
  divisions and compare projected results with tolerances. Check generated
  assembly before depending on vectorization or relaxed compiler math.
- VIF0 feeds VU0, useful for measured local math work. VIF1 unpacks geometry
  and loads VU1 programs. GIF accepts VU1 XGKICK (PATH1), VIF1 DIRECT
  (PATH2) and GIF DMA (PATH3). Keep display ownership separate from packet
  lifetime. [PS2Build GS](https://ps2build.dev/guide/architecture/graphics-synthesizer)
  and [PS2tek DMAC](https://psi-rockin.github.io/ps2tek/#dmac) describe the paths.
- One DMA quadword is 16 bytes. Align independently mutable buffers to
  64-byte cache lines. Write back cached sources including referenced
  payloads before submission. Keep destinations isolated, synchronize and
  invalidate stale CPU lines around device writes. Do not mix cached and
  uncached writes to live buffers. Bound channel waits, record the last
  completed stage and stop reuse on timeout. Interrupt handlers should only
  publish bounded completion state. Avoid global DMA resets while SIF is live.
- Treat NTSC and PAL as separate timing profiles. Nominal field rates near
  59.94 and 50 Hz give roughly 16.7 and 20 ms per field or 33.4 and 40 ms
  every other field. Field cadence and completed game frames are distinct.
  Use measured elapsed time, a 1/60 simulation step and the contract's
  four-step cap. Test counter wrap explicitly. The game counts updates,
  discarded steps and presents using the SDK's 64-bit system timer.

## Memory card saves

The game uses console slot 1, port 0 and subslot 0 in
[libmc](https://github.com/ps2dev/ps2sdk/blob/master/ee/rpc/memorycard/include/libmc.h).
The homebrew directory is `mc0:/P2E-XXXXXXXX`. The eight uppercase hexadecimal
digits encode the full PAK `game_id`. An application prefix avoids claiming a
licensed regional game serial. The name is short, contains no user-provided
path characters and stays stable across a title change when the project ID
is fixed. Projects sharing an ID share saves.

The PS2Build `mc` library talks to the ROM's MCSERV, or to PS2SDK's on an MMCE
boot, with the same commands. The boot code loads SIO2MAN once for pads and cards
and reuses MCMAN when booting from a card.
MCSERV starts after the PAK, pad and audio initialization. A service failure
disables saves. Card detection happens on demand, with no formatting or
automatic writes. The driver checks submission, completion, byte counts and
close results. Missing files read as empty. Missing, unusable or unformatted
cards report `NO_DEVICE`, insufficient space reports `FULL`, and other RPC
or file failures report `IO_ERROR`. A card command waits for the ROM service
to complete. A hung IOP has no independent watchdog.

The first write creates `icon.sys` and `crystal.icn` with the directory.
The [ICN](https://www.psdevwiki.com/ps2/ICN_Files) is an original faceted
crystal with a single shape and a solid white RLE texture. The browser title
uses full-width Shift-JIS letters, digits and common ASCII punctuation,
wrapping at 16 characters. Other characters display as question marks.
The driver writes the model first and `icon.sys` last. A missing or short
`icon.sys` on a later save triggers a retry of interrupted setup. A full-size
header leaves both browser files untouched. The shared runtime handles the
two copies per slot, checksums and verification.

## Scene loading, texture residency and streamed music

[loader.c](../runtime/ps2/ee/loader.c) reads the 80-byte PAK 6 header, then
`resident_size` bytes, into the fixed 9 MiB buffer. On entering a scene whose
group differs it reads that group behind the resident part, in 32 KiB chunks,
and writes back and invalidates the data cache before and after. The load is
synchronous: the screen holds the last frame while it runs. A restart reads
nothing. `renderer_scene` then waits for GS FINISH and uploads only the
textures the scene draws with, and the mesh bounds check covers whatever has
just arrived.

Streamed music is read by the IOP module ([stream.c](../runtime/ps2/iop/stream.c)),
not by an EE thread. The data ends in the IOP and SPU2 either way, so this
avoids two SIF transfers, and nothing on the EE can starve it: a long frame, a
synchronous group load or a memory card write. A reader thread, at IOP priority 120,
below the ROM's file server (96) because a disc read does not yield the processor to it,
fills eight 8 KiB slots in IOP memory. A higher priority thread polls the voice's next
address every 5 ms and refills the half of a 16 KiB SPU2 ring (at `0x1B8000`)
that the voice has left. Block flags are rewritten so that the voice loops over
the ring, and the file is read round, so the loop point needs no key-on. At
48 kHz mono the buffers hold about 3 s (2.4 s in the slots, 0.3 to 0.6 s in
SPU2 memory).

The EE and the reader share devices through one IOP semaphore. The EE holds it
around each file call of a scene load, so the reader gets a turn between
chunks, and around a whole save when the game runs from a memory card or an MMCE
device. A refill that finds no slot plays silence and counts an underrun; a failed
read is counted and retried, 50 times in a row at most. Both appear in the `P2E audio` log line, and
`stream_underruns` in the profiler line.

Unverified on hardware: the file server's priority on other ROMs, the seek time of a real drive, USB seek and read latency, ps2link `host:`, MCMAN under
a stream and a save, the audible result (nothing was listened to), clicks at
refills or at the loop point, and SPU2 voice address timing.

## I/O choices for subsequent milestones

[SIF and IOP](https://ps2build.dev/guide/architecture/ee-iop-sif) connect EE
clients to resident services. Load only the selected device stack. Keep
argument and data buffers alive through async completion and test boot-path
restoration after reset. The runtime opens a sibling `GAME.PAK` using the SDK
working directory or the removable device's launch directory. See the
[boot cases](HARDWARE_VALIDATION.md) for the PCSX2 coverage.

| Use | Candidate stack | Required checks |
|---|---|---|
| Development | PCSX2 or loader `host:` | Derive sibling PAK path from launch name, preserve host service |
| USB mass storage | USBD, USB mass BD, BDM, FAT, fileXio | Probe mounted devices by contents, batch reads, tolerate removal |
| HDD | DEV9, ATA, APA, PFS | Model and adapter, mount, partition, unmount and cold boot |
| Memory cards | SIO2, MCMAN, MCSERV, mc | Reserve for saves, test full and removed cards, avoid frame writes |
| MMCE | PS2SDK SIO2MAN, PADMAN, MCMAN, MCSERV and mmceman ([used](HARDWARE_VALIDATION.md#mmce-sd2psx-memcard-pro2-and-similar)) | Console and device untested |
| Optical | Launcher's CDVD modules and the ROM file driver ([used](HARDWARE_VALIDATION.md#disc)) | Real media untested |
| Network | DEV9, SMAP, netman and TCP/IP packages | IOP allocation, RPC blocking, disconnect and retry limits |
| Audio | audsrv or libsd-based IOP service | Reserve SPU2 workspace, use offline ADPCM, count stream underruns |

Driver presence alone does not establish a compatible combination or
redistribution grant. Review [port experience](research/ps2-references.md)
and the [validation matrix](HARDWARE_VALIDATION.md) before enabling an export.
