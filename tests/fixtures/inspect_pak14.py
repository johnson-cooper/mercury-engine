"""Check the PAK 14 recook independently of engine headers.

The golden project has no vehicles, track or chase camera, so apart from the
version, three empty scene sections and a lap count of zero it must cook to what
PAK 13 held.
"""

from pathlib import Path
from struct import unpack_from

root = Path(__file__).parent / "golden"
old = (root / "GAME13.PAK").read_bytes()
new = (root / "GAME14.PAK").read_bytes()
assert old[:4] == new[:4] == b"P2PK"
assert unpack_from("<I", old, 4) == (13,) and unpack_from("<I", new, 4) == (14,)
count, total, table, startup, game, resident = unpack_from("<6I", new, 8)
assert (count, table) == (17, 80) and total == len(new)
assert (count, total, table, startup, game, resident) == unpack_from("<6I", old, 8)
assert old[32:72] == new[32:72]  # title, required modules
content, = unpack_from("<Q", new, 72)
hash_value = 14695981039346656037
for byte in new[:72] + bytes(8) + new[80:]:
    hash_value = (hash_value ^ byte) * 1099511628211 & 0xffffffffffffffff
assert content == hash_value

STRIDES = (48, 16, 24, 44, 16, 16, 28, 40, 32, 24, 156, 4, 48, 48, 28, 32, 8, 16, 44, 20, 8, 8, 2, 16, 28, 12, 8,
           32, 60, 12)
scenes = 0
for i in range(count):
    key, kind, at, size, _ = unpack_from("<Q4I", new, table + 24 * i)
    old_key, old_kind, before, old_size, _ = unpack_from("<Q4I", old, table + 24 * i)
    assert (key, kind) == (old_key, old_kind)
    assert at % 16 == 0 and at + size <= total
    blob, was = new[at:at + size], old[before:before + old_size]
    assert unpack_from("<I", blob, 4) == (14,) and unpack_from("<I", was, 4) == (13,)
    if kind != 1:
        assert blob[:4] == was[:4] and blob[8:] == was[8:]
        continue
    scenes += 1
    assert at + size <= resident
    assert blob[8:40] == was[8:40]  # colour, camera, music, collision
    for section, stride in enumerate(STRIDES):
        n, offset = unpack_from("<II", blob, 40 + 8 * section)
        old_n, old_offset = unpack_from("<II", was, 40 + 8 * section)
        assert n == old_n
        assert blob[offset:offset + n * stride] == was[old_offset:old_offset + n * stride]
    for section in range(len(STRIDES), len(STRIDES) + 3):  # vehicles, track points, chase cameras
        n, offset = unpack_from("<II", blob, 40 + 8 * section)
        assert n == 0 and offset <= size
    assert blob[304:320] == was[280:296]  # fade, resident sectors, group
    assert unpack_from("<I", blob, 320) == (0,)  # laps
assert scenes == 2
print(f"PAK 14: {total} bytes, {resident} resident, FNV {content:016x}, {scenes} scenes unchanged but for three empty sections")
