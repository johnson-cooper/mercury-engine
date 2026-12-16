"""Exercise CLI export against a PS2Build ELF and altered copies of it."""

from pathlib import Path
from struct import pack, unpack_from
from subprocess import run
from tempfile import TemporaryDirectory
import sys


def main(cook, elf):
    project = Path(__file__).parent / "golden/project/project.p2proj"
    binary = elf.read_bytes()
    assert binary[:7] == b"\x7fELF\x01\x01\x01"
    table, = unpack_from("<I", binary, 32)
    stride, count, names_index = unpack_from("<HHH", binary, 46)
    strings = table + stride * names_index
    names, names_size = unpack_from("<II", binary, strings + 16)
    markers = []
    for i in range(1, count):
        entry = table + i * stride
        name, = unpack_from("<I", binary, entry)
        if binary[names + name:names + name + 9] == b".p2e_pak\0":
            markers.append(entry)
    section, = markers
    marker, length = unpack_from("<II", binary, section + 16)
    assert length == 12
    magic, version, modules = unpack_from("<4sII", binary, marker)
    assert magic == b"P2EL" and version == 7 and modules & 7 == 7

    def export(out, image):
        return run([cook, "export", project, out, "--elf", image], capture_output=True, text=True)

    def change(offset, data):
        return binary[:offset] + data + binary[offset + len(data):]

    with TemporaryDirectory(prefix="export-elf-", dir="build") as folder:
        root = Path(folder)
        output = root / "game"
        iso = root / "game.iso"
        for target in (output, iso):
            result = export(target, elf)
            assert result.returncode == 0, result.stderr
        assert (output / "GAME.ELF").read_bytes() == binary
        pak = (output / "GAME.PAK").read_bytes()
        assert pak[:8] == b"P2PK\x07\0\0\0"
        disc = iso.read_bytes()
        assert disc[16 * 2048 + 1:16 * 2048 + 6] == b"CD001"

        incompatible = root / "bad.elf"
        other = next(table + i * stride for i in range(1, count) if table + i * stride != section)
        for data, reason in (
            (change(section, pack("<I", 0)), "has no Mercury PAK compatibility marker"),
            (change(marker + 4, pack("<I", 5)), "supports a different PAK version"),
            (change(marker + 8, pack("<I", modules & ~2)), "is missing features required by the cooked PAK"),
            (change(marker + 8, pack("<I", modules | 16)), "has an invalid Mercury PAK compatibility marker"),
            (change(marker, b"ABCD"), "has an invalid Mercury PAK compatibility marker"),
            (change(section + 20, pack("<I", 8)), "has an invalid or duplicate Mercury PAK compatibility marker"),
            (change(other, binary[section:section + stride]), "has an invalid or duplicate Mercury PAK compatibility marker"),
            (change(section + 16, pack("<I", 0xffffffff)), "has truncated ELF section data"),
            (change(section, pack("<I", names_size)), "has an invalid ELF section name"),
            (change(strings + 20, pack("<I", 0xffffffff)), "has an invalid ELF section name table"),
            (change(32, pack("<I", 0)), "has no supported ELF section table"),
            (change(32, pack("<I", 0xffffffff)), "has no supported ELF section table"),
            (change(5, b"\x02"), "is not a little-endian MIPS ELF32 executable"),
            (binary[:51], "has an incomplete ELF header"),
        ):
            incompatible.write_bytes(data)
            for target in (output, iso):
                result = export(target, incompatible)
                assert result.returncode == 1, result
                assert all(text in result.stderr for text in (reason, "Rebuild", "recook")), (reason, result.stderr)
            assert (output / "GAME.ELF").read_bytes() == binary
            assert (output / "GAME.PAK").read_bytes() == pak
            assert iso.read_bytes() == disc and not (root / "game.iso.pak.tmp").exists()
    print(f"PAK {version} marker with module mask {modules:#x}. Folder and ISO export and rejection passed.")


if __name__ == "__main__":
    main(*(Path(arg) for arg in sys.argv[1:]))
