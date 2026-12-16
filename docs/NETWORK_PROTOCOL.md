# Mercury network protocol

Version 1.0 wire contract for the bounded codec, handshake and two-actor game messages. This initial
version is for a controlled LAN. Session identifiers and content fingerprints do not
provide authentication or integrity.

## Datagram framing

One datagram contains one message. The complete UDP payload is 28 through 1200 bytes,
with at most 1172 bytes after the header. Disable IP fragmentation where the platform
supports it. There is no Mercury fragmentation or reassembly. A receiver must detect
truncation, for example by offering a buffer one byte larger than the protocol maximum
or by checking the transport's truncation indication. See [UDP Usage Guidelines](https://www.rfc-editor.org/rfc/rfc8085.html).

Integers are unsigned and little-endian. Offsets are byte offsets from the start of the
datagram. Load and store bytes explicitly and allow unaligned input.

| Offset | Bytes | Field | Version 1.0 value or rule |
|---:|---:|---|---|
| 0 | 4 | Magic | Bytes `4d 45 52 43` (ASCII `MERC`) |
| 4 | 1 | Major | 1 |
| 5 | 1 | Minor | 0 |
| 6 | 1 | Kind | Message table below |
| 7 | 1 | Flags | Bit 0 is ACK_VALID. Bits 1–7 are zero |
| 8 | 4 | Session | Server-assigned per-peer session ID. Zero before assignment |
| 12 | 4 | Sequence | Per-direction sequence number for established traffic |
| 16 | 4 | Acknowledgment | Newest sequence received in the opposite direction |
| 20 | 4 | Previous acknowledgments | Bit 0 acknowledges ack−1, bit 31 acknowledges ack−32 |
| 24 | 2 | Body length | Exactly datagram length minus 28 |
| 26 | 2 | Reserved | Zero |

With ACK_VALID clear, acknowledgment and previous acknowledgments must be zero. An
acknowledgment of sequence zero is valid with ACK_VALID set. HELLO, WELCOME and REJECT
have a sequence of zero and clear ACK_VALID. They sit outside established sequencing.

## Messages

Body offsets below are relative to byte 28. Reserved body bytes are zero. A content
fingerprint is an opaque 64-bit value. The generic control vectors use fixed values and
the two-actor game profile derives it from the cooked data as specified below.

| Kind | Name | Direction | Session | Body |
|---:|---|---|---|---|
| 1 | HELLO | Client → server | Zero | 16 bytes. Attempt nonce u64 at 0, content fingerprint u64 at 8 |
| 2 | WELCOME | Server → client | Nonzero | 24 bytes. Echoed nonce u64 at 0, matching fingerprint u64 at 8, server tick u32 at 16, player slot u8 at 20, simulation Hz u8 at 21, snapshot Hz u8 at 22, reserved u8 at 23 |
| 3 | REJECT | Server → client | Zero | 12 bytes. Echoed nonce u64 at 0, reason u8 at 8, reserved bytes at 9–11 |
| 4 | ACK_ONLY | Either | Nonzero | Zero bytes, ACK_VALID required |
| 5 | READY | Client → server | Nonzero | Zero bytes, ACK_VALID optional |
| 6 | INPUT | Client → server | Nonzero | 48 bytes, ACK_VALID optional |
| 7 | SNAPSHOT | Server → client | Nonzero | 44 bytes, ACK_VALID optional |

Nonces must be nonzero. WELCOME player slots are 0–15, with a lower cap enforced by the
server's configured player capacity. Simulation Hz is 1–60, and snapshot Hz is 1 through
simulation Hz. These encode scheduling parameters and do not guarantee performance or player
capacity. REJECT reason 1 means content mismatch and 2 means capacity unavailable. Kind and
reason identifiers outside these tables are rejected. A zero content fingerprint is encodable.

### Two-actor gameplay messages

INPUT contains the newest command tick as u32 at offset 0, the sample count as u8 at
offset 4, and three reserved zero bytes. The count is 1 through 4. Four ten-byte sample
positions follow at offset 8. Sample `i` is for `newest_tick - i` modulo 2³². Positions
beyond the count are zero. Within a sample, offsets 0, 2, 4, 6 and 8 hold the u16 held-button
mask followed by signed i16 left x, left y, right x and right y. The mask allows bits in
`0xfcf9`. Each axis is in [-32767, 32767] and maps to [-1, 1] by division by 32767,
with positive y down. The server binds the session and source endpoint to its assigned
player slot and derives edges from accepted held state.

SNAPSHOT contains the next simulation tick as u32 at offset 0 and scene asset ID as u64
at offset 4. Two 16-byte actor entries follow at offset 12, in player-slot order. Within
an entry, offset 0 holds the u64 authored entity ID and offsets 8 and 12 hold x and y
as signed i32 counts of 1/256 world units. The scene ID and both actor IDs are nonzero,
and the actor IDs are distinct. Snapshot values are authoritative samples of the world
after its previous tick. A client validates the IDs against its cooked scene.

Gameplay packets use the established per-direction sequence space. Receive paths check
phase, endpoint, session and direction before recording packet receipt. Game logic checks
tick windows independently of packet receipt and accepts at most one command per slot
per tick. The first valid command for that tick wins. For a tick with no command the server
repeats the slot's last applied state, for at most 15 consecutive ticks, then applies neutral.
A neutral step between two held states would read as a new button press.
The dedicated-server slice advances at the runtime's fixed 60 Hz. The first snapshot
schedule uses 15 Hz. Use a gameplay fingerprint made with FNV-1a-64 over the ASCII bytes
`MERCURY-2D-1` followed by the PAK 6 content hash in little-endian order. This separates
the first game profile from generic handshake fixtures using the raw content hash.

The client selects a fresh nonce per attempt and retries the same HELLO with a bounded
deadline and increasing intervals. The server accepts exactly version 1.0 and compares
content before creating a pending session. The pending table is bounded and expires.
A repeat HELLO from the same endpoint with the same nonce and fingerprint reuses the
pending reply and session ID. A client only accepts WELCOME or REJECT from its configured
endpoint for its outstanding nonce, and verifies the fingerprint in WELCOME. The server
confirms the session on READY from the bound endpoint with the assigned ID. READY begins
established sequencing and the server may acknowledge it with ACK_ONLY. The client can
retry READY with a new sequence at bounded intervals until one is acknowledged. A duplicate
WELCOME must preserve the existing sequence counters. Packets from unsupported versions get
no response and the client times out. Rate and expiry policy belong to the session implementation.

## Established sequence handling

Each direction maintains a receive window of the newest accepted sequence and a 32-bit
history. The first accepted sequence initializes newest and clears history. Use unsigned
32-bit subtraction modulo 2³². Given `delta = incoming - newest`, delta zero is a
duplicate, and 1 through 0x7fffffff is ahead. Delta 0x80000000 is ambiguous and rejected.
For older packets compute `age = newest - incoming`. Ages 1–32 are new only when that
history bit is clear. Larger ages are stale. The sender starts its counter at zero and
increments once per established datagram.

For an advance of 1–31, shift history left by delta and set bit delta−1 for the former newest.
For an advance of exactly 32, set only bit 31. For a greater advance, clear history.
An accepted older packet sets the corresponding bit without moving newest. Duplicate,
stale and ambiguous packets leave the window unchanged. A sender matches ACKs against
actual outstanding sequences from the same session and endpoint. A datagram ACK is
receipt information. Later reliable game events need their own bounded retry and
deduplication policy. ACK_ONLY never triggers a standalone ACK in response.

## Validation and module boundary

Reject unsupported versions, bad magic, unknown flags or kinds, any reserved byte that
is nonzero, inconsistent lengths, invalid fields and truncation before processing input.
Decoding a valid datagram only establishes that its bytes conform. Direction, endpoint,
session, nonce and content matching precede any session or gameplay mutation. Keep the
server authoritative for player commands and state. Reject stale or out-of-range commands
and invalid entity identities when game message formats are defined.

The codec and bounded in-process transport live in `runtime/net/`. The portable
simulation and codecs do not call sockets or wait. PS2 adapters and resource budgets are
tracked in M-013 and the [PS2 audit](research/mercury-audit-ps2.md).
See the [PS2Build networking guide](https://ps2build.dev/guide/architecture/networking).

## Golden HELLO

Nonce `0x0123456789abcdef` and fingerprint `0x1122334455667788` encode as 44 bytes.

```text
4d 45 52 43 01 00 01 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 10 00 00 00 ef cd ab 89
67 45 23 01 88 77 66 55 44 33 22 11
```
