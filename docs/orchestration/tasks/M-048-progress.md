# M-048 report: PS2 network client

Branch `johnson-cooper/mercury-ps2net`, base `495b55b`. Worker: claude-sonnet-5-5, effort high.

A PS2 build of the arena joins the dedicated server as one of its two players over PCSX2's
emulated Ethernet adapter. The server is authoritative and the wire protocol is unchanged.
**Nothing is proven on hardware**: that needs a console with a network adapter.

## Commits

| Commit | Content |
|---|---|
| `3ba140f` | Portable client states (`netplay.c`), `NETWORK.CFG` parser, session keepalive, server `--join` / `--after-result`, CTests |
| `82f8aa5` | The `network` feature, staging, export and editor |
| `5d57a26` | PS2 layer `runtime/ps2/net/`, main loop, on-screen messages |
| `ad75ccc` | PCSX2 check `tests/emulator/network.mjs` |
| `61af99e` | Network-off symbol check in `features.mjs`, suite step |
| `fa7d099` | Documentation |
| `3c5b22e` | Address line waits for sector reads like every other line |
| the commit holding this report | Five by seven message font (N looked like M), final figures |

## Decisions

- **Feature.** `network`, bit 10, needs `3d`, left out of new and older projects
  (`kDefaultFeatures`). It is a platform capability like saving: no `P2E_MODULE` bit, no PAK
  requirement, no ELF marker change, and the PAK is byte-identical with it and without (tested).
  Consequence: `p2cook export --elf` cannot tell that a supplied ELF was built without it.
- **A network build is only a client** of its startup scene, which must have two first-person
  players. There is no offline play in it. Editor Play is unaffected.
- **Main thread priority 96** with the feature (64 without): EE lwIP and NetMan threads run at
  86 to 89 and the game loop never sleeps.
- **Export.** `NETWORK.CFG`: the project's `network.cfg` if present, else a template with no
  server, which never replaces an existing file. `LICENSES.TXT` gains lwIP's BSD notice.
- **Server options added** for scripted matches: `--join seconds` (0 for ever) and
  `--after-result ticks`.

## Commands and results (2026-12-17, this computer)

- MSVC Release, `cmake --build build --config Release`: 0 warnings.
  `ctest --test-dir build -C Release`: 42 of 42 passed. New: `netconfig`,
  `netplay_client_states` (every state against a fake network, then two clients against the arena
  server in process with 10% loss, duplication and delay: a match to its result, link loss, server
  stopped and replaced).
- ASan, `cmake -S . -B build/asan -DP2E_ASAN=ON`, Release: 42 of 42 passed. That build prints
  MSVC notices C5072 and LNK4302 (ASan without debug information), mostly from SDL.
- Network off against baselines built from `495b55b` (staged and unstaged): the loaded image is
  identical except the 8 bytes of the build time. `.text` 381,540, `.data` 269,116, `.bss`
  10,811,620 by `size` before and after. `game.elf` with debug data: staged 2,607,960 before,
  2,607,880 after; unstaged 2,606,936 before, 2,606,988 after.
- Network cost and PCSX2 figures:
  [memory budgets](../../MEMORY_BUDGETS.md#network-client-m-048).
- `node tests/emulator/network.mjs ...`: PASS. Console and server final positions, variables and
  entity hash equal, clean and with a tenth of datagrams dropped on a fixed address. Last run, on
  the finished code: 0 late frames in 2,519 and 2,188 connected frames; frame work 1.21 and
  1.30 ms average, 3.10 ms worst; 296 datagrams dropped in the loss run; IOP free 1,191,936;
  largest datagram 76 bytes. Server replaced mid-match and rejoined from the pad; missing and
  unfinished file, no server, other game data and no adapter each said on screen. Its pictures
  were looked at and every message reads correctly. Earlier pictures had a 3 by 5 font with
  letters that read as others and a panel over the result banner; both are fixed.

## Full emulator suite

`tests/emulator/suite.ps1 -OutDir runtime/ps2/build/suite-m048`, on `3c5b22e`, about 53 minutes:
**51 of 52 passed, `sectors` failed.** Step logs are in `suite-m048/logs`.

Passed: build-vu, build-ee, build-off, build-lean, vu_layout, scene-starter, scene-vu, scene-ee,
scene-profile-off, scene-alpha, scene-near, scene-rotate, scene-missing, scene-corrupt,
scene-platformer, scene-roundtrip, scene-restart, scene-dense, scene-transforms, compare,
compare-menu, indexed, atlas, effects, vehicles, walkthrough, boot, memory, profile, diag, dma,
saves, gameplay, combat, enemy, arena, network, dialogue, rpg, racing, streaming, mixer, disc,
mmce, saves-mmce, crash, recovery, soak-short, skinning, animation, features.

Failed: `sectors`, "A frame was late while a sector loaded from the disc" (`late=1` on the fifth
disc load). It is this instance's setting, not this task's code:

| Cooker and ELF | `EthEnable` | `sectors` |
|---|---|---|
| M-048 | true | one late frame |
| `495b55b` ELF, current cooker | true | one late frame |
| `495b55b` cooker and ELF | true | one late frame |
| `495b55b` cooker and ELF | false | pass |
| M-048 (`3c5b22e`) | false | pass |

The network check had needed Ethernet set up in the private instance, which was left enabled.
The setting is as it was (`EthEnable = true`). The suite was not run again as a whole.

After the suite only the message font changed (`renderer.c`, inside `P2E_FEATURE_NETWORK`, so
other builds compile as before). `network.mjs` was run again on it and passed.

## Not done, and limits

- Hardware: not run. DHCP, link negotiation time, adapter detection and lwIP under a real
  network are all unproven. The 6 s grace before "no link" is a guess for a console.
- No prediction or lag compensation (M-049).
- `p2cook budget` does not count the network's memory.
- A launcher that keeps its own network stack running (ps2link) is not supported.
- A changed `NETWORK.CFG` is read again only while it is the thing on screen; otherwise restart.
- Server address is IPv4 only.
- `network.mjs` needs a private LAN address and Node allowed to listen on it; no firewall or
  adapter setting of this computer was changed. It sets `EthEnable` and `InterceptDHCP` in the
  private instance and restores the file. Its pictures and logs show the LAN address and are not
  committed.

## For the coordinator

A private PCSX2 instance with `EthEnable = true` fails the suite's `sectors` step (table
above). `network.mjs` turns it on itself, so instances need only `EthApi = Sockets`. Either keep
`EthEnable = false` in them, or have `suite.ps1` set it; I changed neither.

Records, README, CHANGELOG and website are not edited. `node tools/orchestration/check.mjs`
reported the records out of sync before this work began.

Proposed contract section for `docs/INTERFACE_CONTRACTS.md`:

> ## C23 PS2 network client (implemented, M-048)
>
> **Feature.** `network` (bit 10) in the project's list; needs `3d`; not in `kDefaultFeatures`,
> so new and older projects lack it. Not a PAK module: `P2E_MODULE_*`, the ELF marker and the
> cooked PAK are the same either way. Staging states `P2E_FEATURE_NETWORK` 0 or 1 and only with
> 1 adds `ps2/net/*.c`, `net/src/{codec,window,session,netgame,netarena,netplay,netconfig}.c`,
> `net/include`, libraries `ps2ip, netman` and modules `dev9, netman, smap`.
>
> **Settings.** `NETWORK.CFG` beside `GAME.PAK`, at most 1,024 bytes, `key=value` with `server`
> (required), `port`, `ip` (`dhcp` or fixed), `netmask`, `gateway`, `actor`; `p2e/netconfig.h`
> parses it and any unknown, repeated or bad entry refuses the file.
>
> **Client.** `p2e/netplay.h` holds the states and messages over `p2e/session.h` and
> `p2e/netarena.h`; no sockets, clocks or allocation. The caller reports adapter, link and
> address and supplies open, close, send and nonblocking receive. On PS2 the main thread alone
> calls it; `network_tick` replaces `p2e_world_update`; only views run; scene changes are not
> followed. At most 64 datagrams a frame.
>
> **Session.** Wire 1.0 unchanged. A client with no command to send sends ACK_ONLY once a
> second; every new attempt uses a new source port and nonce.
