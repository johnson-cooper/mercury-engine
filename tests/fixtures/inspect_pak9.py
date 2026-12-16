"""Check the PAK 9 recook independently of engine headers.

The golden project has no game data, so apart from the version it must cook to
what PAK 8 held.
"""

from pathlib import Path
from struct import unpack_from

root = Path(__file__).parent / "golden"
old = (root / "GAME8.PAK").read_bytes()
new = (root / "GAME9.PAK").read_bytes()
assert old[:4] == new[:4] == b"P2PK"
assert unpack_from("<I", old, 4) == (8,) and unpack_from("<I", new, 4) == (9,)
count, total, table, startup, game, resident = unpack_from("<6I", new, 8)
assert (count, table) == (17, 80) and total == len(new)
assert (count, total, table, startup, game, resident) == unpack_from("<6I", old, 8)
assert old[32:72] == new[32:72]  # title, required modules
content, = unpack_from("<Q", new, 72)
hash_value = 14695981039346656037
for byte in new[:72] + bytes(8) + new[80:]:
    hash_value = (hash_value ^ byte) * 1099511628211 & 0xffffffffffffffff
assert content == hash_value == 0xe66d7754d735a814

scenes = 0
for i in range(count):
    key, kind, at, size, _ = unpack_from("<Q4I", new, table + 24 * i)
    assert (key, kind, at, size) == unpack_from("<Q3I", old, table + 24 * i)
    assert kind != 8 and at % 16 == 0 and at + size <= total  # no game data entry
    blob, was = new[at:at + size], old[at:at + size]
    assert unpack_from("<I", blob, 4) == (9,) and unpack_from("<I", was, 4) == (8,)
    assert blob[:4] == was[:4] and blob[8:] == was[8:]
    scenes += kind == 1
assert scenes == 2
print(f"PAK 9: {total} bytes, {resident} resident, FNV {content:016x}, unchanged but for the version")
