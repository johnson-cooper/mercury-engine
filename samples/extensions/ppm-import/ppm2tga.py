"""Sample Mercury Engine importer: ppm2tga.py input.ppm output.tga"""
import pathlib
import re
import struct
import sys


def convert(source, target):
    data = pathlib.Path(source).read_bytes()
    # "P6", width, height, maximum, one whitespace byte, then RGB triples.
    gap = rb"(?:\s|#[^\n]*\n)+"
    header = re.match(rb"P6" + gap + rb"(\d+)" + gap + rb"(\d+)" + gap + rb"(\d+)\s", data)
    if not header:
        sys.exit("Not a binary PPM (P6) file.")
    width, height, maximum = (int(v) for v in header.groups())
    if maximum != 255 or not (0 < width <= 1024 and 0 < height <= 1024):
        sys.exit("Only 8-bit images up to 1024x1024 are supported.")
    pixels = bytearray(data[header.end():header.end() + width * height * 3])
    if len(pixels) != width * height * 3:
        sys.exit("The file is shorter than its header says.")
    pixels[0::3], pixels[2::3] = pixels[2::3], pixels[0::3]  # TGA stores blue first
    # Uncompressed true colour, 24 bits, rows from the top.
    tga = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, width, height, 24, 0x20)
    pathlib.Path(target).write_bytes(tga + pixels)
    print(f"{width}x{height} texture")


if __name__ == "__main__":
    convert(sys.argv[1], sys.argv[2])
