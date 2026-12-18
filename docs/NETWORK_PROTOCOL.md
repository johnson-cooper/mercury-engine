# Mercury network protocol

Version 2.0 wire contract for the bounded codec, the handshake, the two-actor game messages, the
arena's world snapshot, the party game's snapshot and the race's snapshot. This version is for a controlled LAN. Session identifiers and content
fingerprints do not provide authentication or integrity.

2.0 replaces 1.0 (M-049): the arena's WORLD_SNAPSHOT carries two to four actors with what a
client needs to predict its own, and 48 variables, and INPUT says how far behind its tick the
sender was looking. The other messages differ only in the version byte. A 2.0 server
[refuses 1.0](#version-1).

M-055 added the arena match lifecycle to WORLD_SNAPSHOT (a two-byte-longer body prefix, see
[Arena world snapshot](#arena-world-snapshot)). The header stays 2.0: the arena's content
fingerprint changed (`MERCURY-FPS-2`), so a pre-M-055 arena peer is refused at the handshake with
REJECT content mismatch instead of misreading the longer body. No other message changed.

M-050 added [PARTY_SNAPSHOT](#party-snapshot) (kind 9) for the two-player role-playing game. No
other message changed, so the version stays 2.0; an older 2.0 peer rejects the new kind as unknown,
and cannot join a party server anyway because the content fingerprints differ.

M-056 added [RACE_SNAPSHOT](#race-snapshot) (kind 10) for the networked race. **Version decision:**
the header stays 2.0, as it did for PARTY_SNAPSHOT: no existing message changes, an older 2.0 peer
rejects kind 10 as unknown, and cannot join a race server anyway because the race's content
fingerprint (`MERCURY-RACE-1` below) differs from every other game's, so a peer of another game is
refused at the handshake with REJECT content mismatch.

## Datagram framing

One datagram contains one message. The complete UDP payload is 28 through 1200 bytes,
with at most 1172 bytes after the header. Disable IP fragmentation where the platform
supports it. There is no Mercury fragmentation or reassembly. A receiver must detect
truncation, for example by offering a buffer one byte larger than the protocol maximum
or by checking the transport's truncation indication. See [UDP Usage Guidelines](https://www.rfc-editor.org/rfc/rfc8085.html).

Integers are unsigned and little-endian. Offsets are byte offsets from the start of the
datagram. Load and store bytes explicitly and allow unaligned input.

| Offset | Bytes | Field | Version 2.0 value or rule |
|---:|---:|---|---|
| 0 | 4 | Magic | Bytes `4d 45 52 43` (ASCII `MERC`) |
| 4 | 1 | Major | 2 |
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
| 8 | WORLD_SNAPSHOT | Server → client | Nonzero | 208 + 24 × actors + 18 × count bytes, 1–4 actors, count 0–48, ACK_VALID optional |
| 9 | PARTY_SNAPSHOT | Server → client | Nonzero | 196 + items + quests + ⌈entities/8⌉ + 8 × moved bytes, ACK_VALID optional |
| 10 | RACE_SNAPSHOT | Server → client | Nonzero | 18 + 48 × cars bytes, 1–4 cars, ACK_VALID optional |

Nonces must be nonzero. WELCOME player slots are 0–15, with a lower cap enforced by the
server's configured player capacity. Simulation Hz is 1–60, and snapshot Hz is 1 through
simulation Hz. These encode scheduling parameters and do not guarantee performance or player
capacity. REJECT reason 1 means content mismatch and 2 means capacity unavailable. Kind and
reason identifiers outside these tables are rejected. A zero content fingerprint is encodable.

### Two-actor gameplay messages

INPUT contains the newest command tick as u32 at offset 0, the sample count as u8 at
offset 4, `view_lag` as u8 at offset 5 and two reserved zero bytes. The count is 1 through 4.
`view_lag` is how many ticks before the newest command tick lay the state the sender had on
screen, 0 for no claim; only the arena server reads it ([lag compensation](#lag-compensation)),
and the two-actor client sends 0. Four ten-byte sample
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
deadline and increasing intervals. The server accepts exactly version 2.0 and compares
content before creating a pending session. The pending table is bounded and expires.
A repeat HELLO from the same endpoint with the same nonce and fingerprint reuses the
pending reply and session ID. A client only accepts WELCOME or REJECT from its configured
endpoint for its outstanding nonce, and verifies the fingerprint in WELCOME. The server
confirms the session on READY from the bound endpoint with the assigned ID. READY begins
established sequencing and the server may acknowledge it with ACK_ONLY. The client can
retry READY with a new sequence at bounded intervals until one is acknowledged. A duplicate
WELCOME must preserve the existing sequence counters. Rate and expiry policy belong to the
session implementation.

### Seats and half-open handshakes

A HELLO reserves a seat until its READY, or for 10 seconds. HELLO costs a sender nothing, so
reservations alone must not keep anyone out: when every seat that nobody sits in is reserved, a
further HELLO from a new endpoint is still answered with WELCOME, but the server keeps nothing
for it. The session ID of such a WELCOME is derived from the endpoint, the seat offered, the
time and a number of the server's run, and has its top bit set; reserved sessions count up from
1. A READY from that endpoint with that ID within 10 seconds takes the seat, ending whatever
reservation was on it. REJECT reason 2 therefore means that every seat has a client in it, or
that the endpoint already holds a session of another attempt.

Two clients that are offered the same seat this way cannot both have it: the second's READY is
not answered, and it tries again. That happens only when more clients ask at once than there
are free seats, or while such HELLOs arrive. A client's messages are the same in both cases.

This does not make the server safe against a hostile network. The ID is not a secret from
anyone who reads the traffic; a peer that completes the handshake holds a seat like any player;
and a sender that forges a player's address and port and uses its session ID can move that
player's receive window ahead, after which the server drops the player's own datagrams until
it frees the seat and the client joins again. A flood fast enough to fill the server's socket
buffer loses honest datagrams with its own.

### Version 1

A 1.0 HELLO (44 bytes, otherwise well formed) is answered with a 40-byte 1.0 REJECT that echoes
its nonce, with reason 1, content mismatch, so that a 1.0 client says at once that the server
will not take it. No state is kept for it. Every other datagram of an unsupported version gets no
response, and the client times out. A 2.0 client meeting a 1.0 server gets no answer.

### Arena world snapshot

The arena profile uses the handshake, INPUT and the input, timing, repeat and neutral rules above,
and answers with WORLD_SNAPSHOT (kind 8) instead of SNAPSHOT, at 15 Hz. Its fingerprint is
FNV-1a-64 over the ASCII bytes `MERCURY-FPS-2` followed by the PAK content hash in little-endian
order, so a client of one profile cannot join a server of the other.

The server simulates at 60 Hz. It has one to four players; a client binds the arena template's
second, third and fourth players by their entity IDs, or those its settings name.

| Body offset | Bytes | Field |
|---:|---:|---|
| 0 | 4 | Next simulation tick, u32 |
| 4 | 8 | Scene asset ID, u64, nonzero |
| 12 | 1 | Actor count `a`, u8, 1 to 4. The arena server sends 2 to 4 |
| 13 | 1 | Entry count, u8, at most 48 |
| 14 | 2 | Zero |
| 16 | 24 × a | Actors, in player-slot order |
| 16 + 24a | 192 | Game variables 0–47, i32 each |
| 208 + 24a | 18 × count | Entity entries |

| Actor offset | Bytes | Field |
|---:|---:|---|
| 0 | 12 | Position, three IEEE 754 single-precision values, x, y, z |
| 12 | 4 | Vertical speed, the same |
| 16 | 4 | Yaw and pitch as i16 fractions of pi (32767 is pi). -32768 is rejected |
| 20 | 2 | Buttons held by the command last applied, the INPUT mask |
| 22 | 1 | Flags. Bit 0 is grounded, bit 1 is present; the other bits are zero |
| 23 | 1 | Serial: it changes when the actor respawns, is put elsewhere or the scene is entered again |

The position and speed are sent as they are so that a client's prediction starts from the
server's exact state. A value that is not finite or is beyond ±131072 is rejected. A client
refuses a snapshot with more actors than it has bound, and treats the players past the count as
absent. The largest datagram, four actors and 48 entries, is 1198 bytes.

| Entry offset | Bytes | Field |
|---:|---:|---|
| 0 | 2 | Dense entity index, u16, below 2048, strictly increasing over the entries |
| 2 | 1 | Flags. Bit 0 is enabled; the other bits are zero |
| 3 | 1 | Zero |
| 4 | 6 | Local position, three i16 in 1/64 world unit |
| 10 | 8 | Local rotation quaternion, four i16 in 1/32767. -32768 is rejected, as is all zero |

The server sends each entity whose enabled flag, position or rotation differs from the authored
scene, leaving out the actors and entities on the 2D canvas (sprites, text, tilemaps and 2D
players). A client puts every other such entity back to its authored state, so any one snapshot is
complete and a lost one costs nothing. If more than 48 differ, the server sends the lowest indices
and counts the rest. A client rejects an entry that names an entity it does not replicate.
Positions beyond ±511.98 units are clamped in an entity entry.

An established client with no command to send, while it waits for the other player or after a
scene it cannot follow, sends ACK_ONLY once a second so that the server does not expire its
slot. This uses the message as defined; a server needs nothing for it.

### Prediction, interpolation and lag compensation

These are how the arena's two ends use the messages; only `view_lag` is on the wire for them.

**Prediction.** A client runs its own actor's movement from each command it sends, with the
runtime's controller and collision. On a snapshot it takes its actor's state and runs again the
commands from the snapshot's next tick on (at most 64 kept), by the server's repeat rule where
one is missing. A difference up to 1 unit and 0.5 radians is blended away (15% of what is left
each tick); a larger one, a respawn or a new scene is taken at once. Every rule stays the
server's.

On PS2, the arena reconciles local movement once after polling the socket each frame, using
the newest accepted snapshot of the current scene. The replay can start at most 24 steps.
It checks a 4 ms deadline before each step. If the backlog is larger or the deadline expires
before replay finishes, the client immediately displays the authoritative actor and continues
sending and retaining input. Prediction resumes as soon as a snapshot's replay fits the
budget. The interpolation buffer still takes each accepted snapshot.

**Interpolation.** Other actors and replicated entities are drawn 8 ticks (133 ms) behind the
newest snapshot, between the two snapshots around that moment; the render clock never passes the
newest one. Nothing is blended across a changed serial, across appearing or disappearing, or over
more than 0.4 units a tick.

### Lag compensation

The server remembers which snapshot tick each recent WORLD_SNAPSHOT sequence to a slot carried.
For an INPUT with a nonzero `view_lag` and a valid ACK that names one of them, of tick `A`, the
moment seen is `newest_tick - view_lag` held to `[A - 16, A]`, and the command looks back from
its own tick to that. Without such an ACK it looks back nothing. When a person's rifle fires, the
server rewinds by that much, at most **30 ticks (500 ms)**, over 64 ticks of history of the
moving boxes and targets, posed as a client draws them. A target that has died, respawned or been
put elsewhere since is not hit at its old place. Level geometry, and boxes that nobody can shoot,
block both where they are now and where they were, so a shot never passes a wall that stood
between. Projectiles and drones are not compensated.

A player whose delay and lead together come to more than the limit (a round trip above about
300 ms, with the 133 ms of interpolation) has to lead a moving target by the remainder.

### Party snapshot

The party game is the two-player top-down game of the role-playing template. It uses the handshake,
INPUT and the input, timing, repeat and neutral rules above, and answers with PARTY_SNAPSHOT at
15 Hz. Its fingerprint is FNV-1a-64 over the ASCII bytes `MERCURY-PARTY-1` followed by the PAK
content hash in little-endian order.

Every snapshot holds everything a client shows, so a lost one leaves nothing wrong: the next one
repairs it. A client takes only a snapshot whose tick is newer than the last and that fits its PAK
(the scene, its entity count, the item and quest counts, the dialogue and node, sound entries);
anything else is counted and dropped.

| Body offset | Bytes | Field |
|---:|---:|---|
| 0 | 4 | Next simulation tick, u32 |
| 4 | 8 | Scene asset ID, u64, nonzero |
| 12 | 2 | Entities in the scene, 1 to 512 |
| 14 | 1 | Moved entries, `m`, at most 48 |
| 15 | 1 | Items in the game data, `i`, at most 128 |
| 16 | 1 | Quests in the game data, `q`, at most 32 |
| 17 | 1 | Screen fade, 0 clear to 255 black |
| 18 | 2 | Open conversation's index plus one, or 0 |
| 20 | 2 | Its node; 0 with no conversation |
| 22 | 2 | Focused menu entity, or `0xffff` |
| 24 | 4 | Menu highlight colour |
| 28 | 2 | Number of the newest sound |
| 30 | 1 | Sounds listed, at most 4 |
| 31 | 1 | Zero |
| 32 | 8 | Four u16 PAK sound entries, newest first; unused are zero |
| 40 | 24 | Two players of 12 bytes: x and y as i32 in 1/256 unit, clip u8 (below 4), flags u8 (bit 0 present, bit 1 facing left), two zero bytes |
| 64 | 4 | Equipped items (weapon, armour, third slot) as u8 item numbers, then zero |
| 68 | 128 | Game variables 0 to 31, i32 each |
| 196 | i | Item counts, u8 each |
| 196 + i | q | Quest stages, u8 each |
| … | ⌈entities/8⌉ | One enabled bit for each entity; bits past the count are zero |
| … | 8 × m | Moved entries: entity u16 (rising, below the count), x and y as i16 in 1/4 unit, clip u8 (0 the sprite's own, else forced clip plus one), one zero byte |

A moved entry is sent for an enabled entity, other than the two player bodies, whose position or
forced clip differs from the authored scene. A client puts every other entity back where it was
authored. If more than 48 differ the server sends the lowest indices and counts the rest (the
sample used 4 at most). It changes an entity's enabled flag only when the server's bit for it
changes, so that what a view script shows or hides for its own player stays.

Sounds are numbered as they happen. A client plays each number once, up to the four listed, so a
lost snapshot does not drop one; sounds older than its first snapshot are not played.

The largest message is 832 bytes (512 entities, 48 moved, 128 items, 32 quests). The role-playing
sample's largest was 275.

A client with no command to send, while it waits or loads a scene, sends ACK_ONLY once a second.
The party server frees a seat after **5 seconds** without a datagram from its client; the next
HELLO may take it ([reconnect](MULTIPLAYER.md#leaving-and-coming-back)). A client shows the server
as gone after 3 seconds of silence, so one that lost its link can be refused as full for the
2 seconds between, and tries again.

### Race snapshot

The networked race is the racing template's Sunspur Circuit with two to four cars on a dedicated
server (`p2e/netrace.h`). It uses the handshake, INPUT and the input, timing, repeat and neutral
rules above, and answers with RACE_SNAPSHOT at 15 Hz (every fourth tick). The INPUT carries the
controls only: the cross button is the throttle, square the brake, circle the handbrake, and the D-pad or
the left stick steers. The server alone decides where every car is, its checkpoints and laps, the order,
the finish and the results. Its fingerprint is FNV-1a-64 over the ASCII bytes `MERCURY-RACE-1`
followed by the PAK content hash in little-endian order, so an arena, party or other game's peer is
refused at the handshake.

Every snapshot holds all that a client shows, so a lost one leaves nothing wrong: the next repairs it. A
client takes only a snapshot whose tick is newer than the last and that fits its PAK (the scene, which
must be a race scene of it, and the number of cars its scene has); anything else is counted and dropped.

| Body offset | Bytes | Field |
|---:|---:|---|
| 0 | 4 | Next simulation tick, u32 |
| 4 | 8 | Scene asset ID, u64, nonzero |
| 12 | 1 | Cars, 1 to 4: the seats for people first, then the computer's cars |
| 13 | 1 | Laps of the scene, 1 to 99 |
| 14 | 1 | Lifecycle state (low four bits, 0 to 4), seats (high four bits, 1 to 4) |
| 15 | 1 | Seated seats, a bit each (low four bits), ready seats (high four bits) |
| 16 | 2 | Seconds left in the countdown, results and a limited race, u16 |
| 18 | 48 × cars | Cars of 48 bytes (below) |

| Car offset | Bytes | Field |
|---:|---:|---|
| 0 | 12 | Position x, y, z of the centre of its sphere, IEEE 754 single |
| 12 | 12 | Velocity x, y, z in metres a second |
| 24 | 4 | Heading in radians, within ±π (0 looks along −z, more turns left) |
| 28 | 6 | The ground it tilts with: three i16 in 1/32767 |
| 34 | 1 | Laps completed |
| 35 | 1 | The next checkpoint to cross (0 is the start and finish line) |
| 36 | 1 | Place, 1 leads |
| 37 | 1 | Flags: 1 grounded, 2 has control, 4 present, 8 against the track, 16 the computer's; others zero |
| 38 | 1 | Serial: changes when the car is put somewhere else, so that a client does not draw the way there |
| 39 | 1 | Zero |
| 40 | 4 | Finish time in 1/60 s since it first had control; 0 until it finished |
| 44 | 4 | Steps raced since it first had control, until it finished |

A car whose player left, or never came, is not present (flag 4 clear) once its seat is free; see
[the race](MULTIPLAYER.md#networked-race). Positions are exact single-precision values, so a client
that predicts its own car with the same 1/60 s step lands where the server did when the commands were
the same, and a snapshot is a state to restart from rather than a delta.

**What is sent, and why it is enough.** The server sends 18 + 48 × cars bytes plus the 28-byte header: at
most 238 bytes, 3570 bytes a second to each client at 15 Hz (measured at the server: 3570 with four
cars). A client sends one 76-byte INPUT a tick at 60 Hz, 4560 bytes a second, repeating the commands the
server has not yet acknowledged. A car is fully described by its state and one control sample, so no
history is needed; 15 Hz is enough because a client draws the cars of others 8 ticks (133 ms) behind
its newest snapshot, between two of them, so that one lost snapshot still leaves two to draw between,
and predicts its own car at the full 60 Hz from its own commands.

The race's largest message is 238 bytes (four cars). A client with no command to send, while it waits
or loads a scene, sends ACK_ONLY once a second, and a server frees a seat after 15 seconds without a
datagram from its client unless it is told another time ([`rejoin`](MULTIPLAYER.md#server-configuration)).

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
simulation and codecs do not call sockets or wait. The PS2 client's adapter and UDP transport
are in `runtime/ps2/net/` ([PlayStation 2 client](MULTIPLAYER.md#playstation-2-client),
[memory](MEMORY_BUDGETS.md#network-client-m-048)); the [PS2 audit](research/mercury-audit-ps2.md)
has the background.
See the [PS2Build networking guide](https://ps2build.dev/guide/architecture/networking).

## Golden HELLO

Nonce `0x0123456789abcdef` and fingerprint `0x1122334455667788` encode as 44 bytes.

```text
4d 45 52 43 02 00 01 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 10 00 00 00 ef cd ab 89
67 45 23 01 88 77 66 55 44 33 22 11
```

## Golden WORLD_SNAPSHOT

Session `0x84030201`, sequence 5, acknowledging 4 and 3. Next tick `0x40302010`, scene
`0x0123456789abcdef`; two actors and one entity. Actor 0 at (1, 1.5, -2), vertical speed -3, yaw
pi and pitch -pi, up and cross held, grounded and present, serial 7. Actor 1 at (131072, -131072,
1/256), serial 255. Variable 0 is 7 and variable 47 is -2; the entry is for entity 2047, enabled,
at (1, -1, 511.98) with rotation (0, 1, 0, -1). The values exercise the encoding and are not a
physical state. The match block is a ready check with three seats, seats 0 to 2 seated, 0 and 2
ready, 258 seconds. It is 304 bytes, checked in `tests/unit/net/test_net.c`.

```text
4d 45 52 43 02 00 08 01 01 02 03 84 05 00 00 00
04 00 00 00 01 00 00 00 14 01 00 00 10 20 30 40
ef cd ab 89 67 45 23 01 02 01 31 57 02 01 00 00
80 3f 00 00 c0 3f 00 00 00 c0 00 00 40 c0 ff 7f
01 80 10 40 03 07 00 00 00 48 00 00 00 c8 00 00
80 3b 00 00 00 00 02 80 00 40 00 00 00 ff 07 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 fe ff ff ff ff 07
01 00 40 00 c0 ff ff 7f 00 00 ff 7f 00 00 01 80
```

## Golden PARTY_SNAPSHOT

Session `0x84030201`, sequence 5, acknowledging 4 and 3. Next tick `0x40302010`, scene
`0x0123456789abcdef` of 10 entities, fade 128, conversation 3 at node 5, focus 7; two sounds (9 and
300, newest number `0x0102`); player 1 at (400, 272), clip 1, present; player 2 at (-1, 1/256),
present and facing left; weapon 2, armour 4; variable 0 is 7 and variable 31 is -2; two item counts
(1, 6), one quest stage (255); entities 0 and 9 enabled; entity 3 at (-1, 400) and entity 9 at the
i16 limits with forced clip 4. The values exercise the encoding and are not a game state. It is 245
bytes, checked in `tests/unit/net/test_net.c`.

```text
4d 45 52 43 02 00 09 01 01 02 03 84 05 00 00 00
04 00 00 00 01 00 00 00 d9 00 00 00 10 20 30 40
ef cd ab 89 67 45 23 01 0a 00 02 02 01 80 03 00
05 00 07 00 ff c4 48 ff 02 01 02 00 09 00 2c 01
00 00 00 00 00 90 01 00 00 10 01 00 01 01 00 00
00 ff ff ff 01 00 00 00 00 03 00 00 02 04 00 00
07 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 fe ff ff ff
01 06 ff 01 02 03 00 fc ff 40 06 00 00 09 00 ff
7f 00 80 04 00
```

## Golden RACE_SNAPSHOT

Session `0x84030201`, sequence 5, acknowledging 4 and 3. Next tick `0x40302010`, scene
`0x0123456789abcdef`, two cars, three laps, a ready check (state 2) on 4 seats with 3 seated and 1
ready, 258 seconds. Car 0, a person's: at (1, 2, −3) going 30 m/s along −z, heading 0.5, up (0, 32767, 0),
lap 1, next checkpoint 2, first, grounded with control and present, serial 9, no finish time, 0x1234 steps
raced. Car 1, the computer's: at (−1.5, 0.25, 100), velocity (1, −2, 0.5), heading −3, up (−1, 32766, 7),
lap 0, checkpoint 1, second, present and the computer's, finished after 256 steps, 255 steps raced.
The values exercise the encoding and are not a game state. It is 142 bytes, checked in
`tests/unit/net/test_net.c` (the bytes were written from this document's offsets, not taken from the
encoder).

```text
4d 45 52 43 02 00 0a 01 01 02 03 84 05 00 00 00
04 00 00 00 01 00 00 00 72 00 00 00 10 20 30 40
ef cd ab 89 67 45 23 01 02 03 41 13 02 01 00 00
80 3f 00 00 00 40 00 00 40 c0 00 00 00 00 00 00
00 00 00 00 f0 c1 00 00 00 3f 00 00 ff 7f 00 00
01 02 01 07 09 00 00 00 00 00 34 12 00 00 00 00
c0 bf 00 00 80 3e 00 00 c8 42 00 00 80 3f 00 00
00 c0 00 00 00 3f 00 00 40 c0 ff ff fe 7f 07 00
00 01 02 14 00 00 00 01 00 00 ff 00 00 00
```
