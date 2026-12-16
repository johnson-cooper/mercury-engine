"""Check the PAK 7 recook independently of engine headers."""

from pathlib import Path
from struct import unpack_from

root = Path(__file__).parent / "golden"
old = (root / "GAME6.PAK").read_bytes()
new = (root / "GAME7.PAK").read_bytes()
assert old[:4] == b"P2PK" and unpack_from("<I", old, 4) == (6,)
assert new[:4] == b"P2PK" and unpack_from("<I", new, 4) == (7,)
count, total, table, startup, game, resident = unpack_from("<6I", new, 8)
assert (count, table) == (17, 80) and total == len(new)
assert (startup, game) == unpack_from("<2I", old, 20)
assert unpack_from("<II", new, 64) == (7, 0)
content, = unpack_from("<Q", new, 72)
hash_value = 14695981039346656037
for byte in new[:72] + bytes(8) + new[80:]:
    hash_value = (hash_value ^ byte) * 1099511628211 & 0xffffffffffffffff
assert content == hash_value == 0x16ba096bae050575

total_texts = 0
for i in range(count):
    key, kind, at, size, _ = unpack_from("<Q4I", new, table + 24 * i)
    old_key, old_kind, before, old_size, _ = unpack_from("<Q4I", old, 80 + 24 * i)
    assert (key, kind) == (old_key, old_kind)
    assert at % 16 == 0 and at + size <= total and unpack_from("<I", new, at + 4) == (7,)
    if kind != 1:
        assert old_size == size
        continue
    assert at + size <= resident
    n, text = unpack_from("<II", new, at + 40 + 10 * 8)
    old_n, old_text = unpack_from("<II", old, before + 40 + 10 * 8)
    assert n == old_n
    for j in range(n):
        record = at + text + j * 156
        old_record = before + old_text + j * 52
        assert new[record:record+52] == old[old_record:old_record+52]
        assert new[record+52:record+156] == bytes(104)
    total_texts += n
    draws, draw = unpack_from("<II", new, at + 40 + 11 * 8)
    old_draws, old_draw = unpack_from("<II", old, before + 40 + 11 * 8)
    assert draws == old_draws
    assert new[at+draw:at+draw+draws*4] == old[before+old_draw:before+old_draw+old_draws*4]
assert total_texts > 0
print(f"PAK 7: {total} bytes, {resident} resident, FNV {content:016x}, {total_texts} legacy text records preserved")
