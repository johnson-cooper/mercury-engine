# Mercury network protocol

Version 1.0 draft wire contract for M-006 packet codec and in-process loopback. A later
task supplies the session state machine, socket adapters and game messages. This initial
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
fingerprint is an opaque 64-bit value. Its production definition and source are assigned
to the asset/simulation contracts. For example vectors during M-006 use fixed values.

| Kind | Name | Direction | Session | Body |
|---:|---|---|---|---|
| 1 | HELLO | Client → server | Zero | 16 bytes. Attempt nonce u64 at 0, content fingerprint u64 at 8 |
| 2 | WELCOME | Server → client | Nonzero | 24 bytes. Echoed nonce u64 at 0, matching fingerprint u64 at 8, server tick u32 at 16, player slot u8 at 20, simulation Hz u8 at 21, snapshot Hz u8 at 22, reserved u8 at 23 |
| 3 | REJECT | Server → client | Zero | 12 bytes. Echoed nonce u64 at 0, reason u8 at 8, reserved bytes at 9–11 |
| 4 | ACK_ONLY | Either | Nonzero | Zero bytes, ACK_VALID required |
| 5 | READY | Client → server | Nonzero | Zero bytes, ACK_VALID optional |

Nonces must be nonzero. WELCOME player slots are 0–15, with a lower cap enforced by the
server's configured player capacity. Simulation Hz is 1–60, and snapshot Hz is 1 through
simulation Hz. These encode scheduling parameters and do not guarantee performance or player
capacity. REJECT reason 1 means content mismatch and 2 means capacity unavailable. Kind and
reason identifiers outside these tables are rejected. A zero content fingerprint is encodable.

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
