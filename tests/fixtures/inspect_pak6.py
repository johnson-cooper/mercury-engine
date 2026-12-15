"""Check the frozen PAK 6 without using the cooker or runtime headers."""

import json
from pathlib import Path
from struct import unpack_from


def fnv(data):
    h = 14695981039346656037
    for byte in data:
        h = (h ^ byte) * 1099511628211 & 0xffffffffffffffff
    return h


root = Path(__file__).parent / "golden"
old = (root / "GAME.PAK").read_bytes()
new = (root / "GAME6.PAK").read_bytes()
scenes = {fnv(path.relative_to(root / "project").as_posix().encode()): path
          for path in (root / "project/scenes").glob("*.p2scene")}
assert old[:4] == new[:4] == b"P2PK"
assert unpack_from("<I", old, 4) == (5,)
version, count, total, table, startup, game, resident = unpack_from("<7I", new, 4)
assert version == 6 and count == 17 and table == 80 and total == len(new)
assert new[20:28] == old[20:28] and new[32:64] == old[32:64]
modules, reserved, content = unpack_from("<IIQ", new, 64)
assert modules == 7 and reserved == 0
assert content == fnv(new[:72] + bytes(8) + new[80:])
for i in range(count):
    asset, kind, at, size, _ = unpack_from("<Q4I", new, table + i * 24)
    previous, old_kind, before, old_size, _ = unpack_from("<Q4I", old, 64 + i * 24)
    assert (asset, kind) == (previous, old_kind)
    assert at % 16 == 0 and at + size <= total and unpack_from("<I", new, at + 4) == (6,)
    if kind != 1:
        assert size == old_size
        continue
    path = scenes.pop(asset)
    assert at + size <= resident and new[at:at+4] == b"P2SC"
    assert new[at+224:at+240] == old[before+208:before+224]  # unchanged groups in this fixture
    for k in range(21):
        n, offset = unpack_from("<II", new, at + 40 + k * 8)
        old_n, old_offset = unpack_from("<II", old, before + 40 + k * 8)
        assert n == old_n and offset == old_offset + 16
    entities = json.loads(path.read_text(encoding="utf-8"))["entities"]
    ids = [int(e["id"], 16) for e in entities]  # fixture is already parent first
    n, dense, m, order = unpack_from("<4I", new, at + 208)
    assert n == m == len(ids) == len(set(ids)) and min(ids) > 0
    assert dense % 16 == order % 16 == 0 and order + 2 * n == size
    assert list(unpack_from(f"<{n}Q", new, at + dense)) == ids
    assert list(unpack_from(f"<{n}H", new, at + order)) == sorted(range(n), key=ids.__getitem__)
    print(f"{path.name} {asset:016x}, {n} entities, {old_size} -> {size} bytes")
assert not scenes
print(f"PAK {len(old)} -> {total}, resident {unpack_from('<I', old, 28)[0]} -> {resident}, FNV {content:016x}")
