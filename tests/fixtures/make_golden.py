#!/usr/bin/env python3
"""Writes the golden project (tests/fixtures/golden/project). Standard library only.

Everything here is original and made by this script: no third-party or game asset.
The committed files are the fixture, not this script: read README.md before running
it again.
"""
import json
import math
import struct
import sys
import zlib
from pathlib import Path

CHECKER, BADGE, FONT, CUBE = (f"{n:016x}" for n in (2, 3, 4, 1))
NONE = f"{0:016x}"


def asset_id(n):
    return f"a1{n:014x}"


def entity_id(n):
    return f"e1{n:014x}"


TILES, HERO, GRID, PEDESTAL, SLAB, CRYSTAL, BLIP, TUNE = (asset_id(n) for n in range(1, 9))


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data.encode("utf-8") if isinstance(data, str) else data)


def dump(path, value):
    write(path, json.dumps(value, indent=2) + "\n")


def asset(root, name, ident, data, **meta):
    write(root / "assets" / name, data)
    dump(root / "assets" / (name + ".meta"), {"id": ident, **meta})


# --- Pictures ----------------------------------------------------------------

def tga(width, height, pixel):
    out = bytearray(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, width, height, 32, 0x28))
    for y in range(height):
        for x in range(width):
            r, g, b, a = pixel(x, y)
            out += bytes((b, g, r, a))
    return bytes(out)


def png(width, height, pixel):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    rows = b"".join(b"\x00" + b"".join(bytes(pixel(x, y)) for x in range(width)) for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def tile_pixel(x, y):
    tile, u = x // 32, x % 32
    edge = u < 2 or y < 2
    if tile == 0:  # brick
        return (90, 60, 40, 255) if edge or y % 16 < 2 else (176, 104, 72, 255)
    if tile == 1:  # plank
        return (180, 140, 80, 255) if y < 10 else (0, 0, 0, 0)
    if tile == 2:  # spikes
        return (200, 200, 210, 255) if y >= 16 + abs((u % 16) - 8) * 2 - 8 else (0, 0, 0, 0)
    return (60, 140, 70, 255) if (u + y) % 7 == 0 else (0, 0, 0, 0)  # grass


def hero_pixel(x, y):  # four 16x16 frames: a blob whose eye moves
    frame, u = x // 16, x % 16
    if (u - 7.5) ** 2 + (y - 7.5) ** 2 > 52:
        return (0, 0, 0, 0)
    if 4 <= y < 7 and frame + 6 <= u < frame + 8:
        return (20, 20, 30, 255)
    return (240, 196, 60, 255)


def grid_pixel(x, y):
    return (70, 80, 100, 255) if x % 16 == 0 or y % 16 == 0 else (150, 160, 180, 255)


# --- Sound -------------------------------------------------------------------

def wav(seconds, hz, rate=22050):
    n = int(seconds * rate)
    data = b"".join(struct.pack("<h", int(9000 * math.sin(2 * math.pi * hz * i / rate) * (1 - i / n)))
                    for i in range(n))
    return (b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt "
            + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16) + b"data"
            + struct.pack("<I", len(data)) + data)


# --- Models ------------------------------------------------------------------

PEDESTAL_OBJ = """# A square frustum.
v -0.5 0 -0.5
v 0.5 0 -0.5
v 0.5 0 0.5
v -0.5 0 0.5
v -0.3 1 -0.3
v 0.3 1 -0.3
v 0.3 1 0.3
v -0.3 1 0.3
vt 0 0
vt 1 0
vt 1 1
vt 0 1
f 4/1 3/2 7/3 8/4
f 2/1 1/2 5/3 6/4
f 3/1 2/2 6/3 7/4
f 1/1 4/2 8/3 5/4
f 8/1 7/2 6/3 5/4
"""

SLAB_OBJ = """# The coarse stand-in for the pedestal.
v -0.4 0 0
v 0.4 0 0
v 0.3 1 0
v -0.3 1 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
f 1/1 2/2 3/3 4/4
"""


def glb():
    positions = [(0, 0.5, 0), (-0.3, 0, 0.3), (0.3, 0, 0.3), (0, 0, -0.35)]
    faces = [(0, 1, 2), (0, 2, 3), (0, 3, 1), (1, 3, 2)]
    binary = b"".join(struct.pack("<3f", *positions[i]) for f in faces for i in f)
    header = json.dumps({
        "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 12, "type": "VEC3",
                       "min": [-0.3, 0, -0.35], "max": [0.3, 0.5, 0.3]}],
        "bufferViews": [{"buffer": 0, "byteLength": len(binary)}],
        "buffers": [{"byteLength": len(binary)}],
    }, separators=(",", ":")).encode()
    header += b" " * (-len(header) % 4)
    return (b"glTF" + struct.pack("<II", 2, 28 + len(header) + len(binary))
            + struct.pack("<I", len(header)) + b"JSON" + header
            + struct.pack("<I", len(binary)) + b"BIN\x00" + binary)


# --- Scenes ------------------------------------------------------------------

counter = [0]


def entity(name, components, **extra):
    counter[0] += 1
    return {"id": entity_id(counter[0]), "name": name, **extra, "components": components}


def t2(x, y, rotation=0.0, sx=1.0, sy=1.0):
    return {"position": [x, y], "rotation": rotation, "scale": [sx, sy]}


def t3(position, scale=(1.0, 1.0, 1.0), rotation=(0.0, 0.0, 0.0)):
    return {"position": list(position), "rotation": list(rotation), "scale": list(scale)}


def sprite(texture, w, h, color=(255, 255, 255, 255), layer=0, **extra):
    return {"texture": texture, "size": [w, h], "color": list(color), "layer": layer, **extra}


def trigger(kind, half, scene="", sound=NONE, **extra):
    return {"kind": kind, "halfSize": list(half), "scene": scene, "sound": sound, **extra}


def mesh(model=CUBE, texture=GRID, color=(255, 255, 255, 255), **extra):
    return {"mesh": model, "texture": texture, "color": list(color), **extra}


def yard():
    width, height = 32, 14
    cells = [[0] * width for _ in range(height)]
    for x in range(width):
        cells[12][x] = cells[13][x] = 1
    for x in range(8, 12):
        cells[9][x] = 2
    cells[11][0] = cells[11][1] = 3
    for x in (5, 14, 23):
        cells[11][x] = 4

    coin = {"transform2d": t2(208.0, 368.0), "spriteRenderer": sprite(BADGE, 20.0, 20.0, layer=1),
            "trigger": trigger("collect", (10.0, 10.0), sound=BLIP)}
    pickup = entity("Pickup", {"transform2d": t2(336.0, 260.0)}, prefab="prefabs/pickup.p2prefab")
    shine = entity("Shine", {"transform2d": t2(0.0, -10.0), "spriteRenderer": sprite(BADGE, 8.0, 8.0, layer=2)},
                   parent=pickup["id"], prefabPart=True)

    entities = [
        entity("Ground", {"transform2d": t2(0.0, 0.0), "tilemap": {
            "tileset": TILES, "tileSize": [32, 32], "tilesetGrid": [4, 1], "size": [width, height],
            "flags": [1, 2, 4, 0], "color": [255, 255, 255, 255], "layer": -10,
            "cells": [" ".join(map(str, row)) for row in cells]}}),
        entity("Hero", {
            "transform2d": t2(96.0, 340.0), "spriteRenderer": sprite(HERO, 32.0, 32.0, layer=5),
            "spriteAnimation": {"grid": [4, 1], "fps": 8.0,
                                "clips": {"idle": [0, 2], "run": [0, 4], "jump": [2, 1], "fall": [3, 1]}},
            "player": {"halfSize": [10.0, 15.0], "moveSpeed": 200.0, "jumpSpeed": 500.0, "gravity": 1300.0,
                       "maxFall": 640.0, "topDown": False, "jumpSound": BLIP, "hurtSound": BLIP},
            "cameraFollow": {}}),
        entity("Coin", coin),
        entity("Zone", {"transform2d": t2(448.0, 368.0), "trigger": trigger("script", (16.0, 16.0)),
                        "script": {"behaviour": "golden_zone"}}),
        entity("Lift", {"transform2d": t2(560.0, 220.0), "spriteRenderer": sprite(CHECKER, 48.0, 12.0),
                        "mover": {"offset": [64.0, 0.0, 0.0], "period": 3.0}}),
        entity("Flag", {"transform2d": t2(700.0, 300.0), "spriteRenderer": sprite(BADGE, 24.0, 24.0),
                        "keyframes": {"loop": True, "autoplay": True, "keys": [
                            {"time": 0.0, "offset": [0.0, 0.0, 0.0], "rotation": [0.0, 0.0, 0.0],
                             "scale": [1.0, 1.0, 1.0]},
                            {"time": 1.5, "offset": [0.0, -40.0, 0.0], "rotation": [0.0, 0.0, 90.0],
                             "scale": [1.5, 1.5, 1.0]}]}}),
        entity("Exit", {"transform2d": t2(864.0, 368.0), "spriteRenderer": sprite(BADGE, 32.0, 32.0),
                        "trigger": trigger("goal", (12.0, 24.0), scene="scenes/hall.p2scene", sound=BLIP)}),
        entity("Counter", {"transform2d": t2(16.0, 16.0),
                           "text": {"text": "COINS {c}/{t} T={v1}", "size": 16.0, "color": [255, 255, 255, 255],
                                    "layer": 100, "world": False},
                           "script": {"behaviour": "golden_counter", "params": [0.5, 0.0, 0.0, 0.0]}}),
        entity("Sign", {"transform2d": t2(300.0, 340.0),
                        "text": {"text": "EXIT >", "size": 16.0, "color": [255, 220, 90, 255], "layer": 3,
                                 "world": True}}),
        entity("Badge", {"transform2d": t2(608.0, 32.0, rotation=15.0),
                         "spriteRenderer": sprite(BADGE, 32.0, 32.0, layer=90, screen=True)}),
        entity("Hidden", {"transform2d": t2(500.0, 100.0), "spriteRenderer": sprite(BADGE, 16.0, 16.0)},
               enabled=False, tag="hidden"),
        pickup, shine,
    ]
    return {"format": "p2scene", "version": 1, "name": "Yard", "clearColor": [40, 60, 90, 255], "music": TUNE,
            "fade": 0.25, "entities": entities}


def hall():
    def block(name, position, scale, texture=GRID, **extra):
        return entity(name, {"transform3d": t3(position, scale), "meshRenderer": mesh(texture=texture),
                             "collider": {"shape": "mesh"}}, **extra)

    door = entity("Door", {"transform3d": t3((0.0, 1.5, -5.0), (12.0, 3.0, 0.4)),
                           "meshRenderer": mesh(color=(200, 120, 80, 255)),
                           "collider": {"shape": "box", "center": [0.0, 0.0, 0.0], "halfSize": [0.5, 0.5, 0.5]},
                           "mover": {"offset": [0.0, 3.5, 0.0], "period": 1.0, "triggered": True}})
    shots = [entity(f"Shot {n}", {"transform3d": t3((4.0, 1.0 + 0.4 * n, 5.0), (0.2, 0.2, 0.2)),
                                  "meshRenderer": mesh(CRYSTAL, CHECKER),
                                  "script": {"behaviour": "golden_shot", "params": [3.0, 0.0, 0.0, 0.0]}},
                    enabled=False, tag="shot") for n in range(2)]
    entities = [
        entity("Walker", {"transform3d": t3((0.0, 1.5, 6.0)),
                          "camera": {"fovY": 65.0, "near": 0.1, "far": 60.0},
                          "fpsPlayer": {"radius": 0.3, "height": 1.7, "eyeHeight": 1.5, "stepHeight": 0.35,
                                        "moveSpeed": 4.0, "turnSpeed": 2.4, "jumpSpeed": 4.5, "gravity": 12.0,
                                        "maxFall": 20.0, "jumpSound": BLIP, "hurtSound": BLIP}}),
        entity("Floor", {"transform3d": t3((0.0, -0.1, -1.0), (12.0, 0.2, 18.0)),
                         "meshRenderer": mesh(lighting="lit"), "collider": {"shape": "mesh"}}),
        entity("Dais", {"transform3d": t3((1.5, 0.05, 3.5), (1.0, 0.1, 1.0)),
                        "meshRenderer": mesh(lighting="baked", tiling=2.0)}),
        block("Left wall", (-6.2, 1.5, -1.0), (0.4, 3.0, 18.0)),
        block("Right wall", (6.2, 1.5, -1.0), (0.4, 3.0, 18.0)),
        block("End wall", (0.0, 1.5, -10.2), (12.0, 3.0, 0.4)),
        entity("Pillar", {"transform3d": t3((2.5, 1.0, -1.0), (1.0, 2.0, 1.0)),
                          "meshRenderer": mesh(lighting="lit"),
                          "collider": {"shape": "box", "center": [0.0, 0.0, 0.0], "halfSize": [0.5, 0.5, 0.5]}}),
        entity("Lamp", {"transform3d": t3((0.0, 2.6, 1.0)),
                        "pointLight": {"color": [255, 214, 160, 255], "intensity": 1.5, "range": 7.0}}),
        entity("Cell", {"transform3d": t3((0.0, 0.8, 2.0), (0.6, 0.6, 0.6)),
                        "meshRenderer": mesh(CRYSTAL, CHECKER, (120, 255, 190, 255), blend="additive", fog=False),
                        "spin": {"degreesPerSecond": [0.0, 90.0, 0.0]},
                        "trigger": trigger("collect", (0.3, 0.6), sound=BLIP, halfDepth=0.3)}),
        entity("Console", {"transform3d": t3((-3.0, 1.0, 0.0), (0.5, 0.8, 0.3)),
                           "meshRenderer": mesh(blend="alpha", color=(80, 220, 255, 160), doubleSided=True),
                           "trigger": trigger("switch", (0.6, 1.0), sound=BLIP, halfDepth=0.6,
                                              target=door["id"], use=True)}),
        door,
        entity("Statue", {"transform3d": t3((-4.0, 0.0, -3.0), rotation=(0.0, 30.0, 0.0)),
                          "meshRenderer": mesh(PEDESTAL, BADGE, lods=[{"mesh": SLAB, "distance": 9.0}],
                                               cullDistance=40.0, blend="cutout")}),
        entity("Bobber", {"transform3d": t3((3.5, 1.2, 1.0), (0.4, 0.4, 0.4)),
                          "meshRenderer": mesh(CRYSTAL, CHECKER),
                          "script": {"behaviour": "golden_bob", "params": [1.0, 0.0, 0.0, 0.0]}}),
        entity("Crate", {"transform3d": t3((-4.0, 0.4, 3.0), (0.8, 0.8, 0.8)),
                         "meshRenderer": mesh(texture=CHECKER),
                         "collider": {"shape": "box", "center": [0.0, 0.0, 0.0], "halfSize": [0.5, 0.5, 0.5]},
                         "keyframes": {"loop": True, "autoplay": True, "keys": [
                             {"time": 0.0, "offset": [0.0, 0.0, 0.0], "rotation": [0.0, 0.0, 0.0],
                              "scale": [1.0, 1.0, 1.0]},
                             {"time": 2.0, "offset": [0.0, 0.0, 2.0], "rotation": [0.0, 180.0, 0.0],
                              "scale": [1.0, 1.0, 1.0]}]}}),
        entity("Gun", {"transform3d": t3((0.0, 0.0, 0.0)), "script": {"behaviour": "golden_gun"}}),
        *shots,
        entity("Lift out", {"transform3d": t3((0.0, 1.0, -8.0)),
                            "trigger": trigger("goal", (1.0, 1.0), scene="scenes/yard.p2scene", halfDepth=1.0,
                                               needsAll=True)}),
    ]
    return {"format": "p2scene", "version": 1, "name": "Hall", "clearColor": [10, 12, 20, 255],
            "environment": {"ambient": [110, 115, 130, 255], "sunDirection": [0.4, 1.0, 0.3],
                            "sunColor": [130, 120, 100, 255], "fogColor": [20, 24, 36, 255],
                            "fogStart": 8.0, "fogEnd": 45.0},
            "entities": entities}


def main(root):
    if (root / "project.p2proj").exists():
        sys.exit(f"{root} already exists. The golden project is frozen: see tests/fixtures/README.md.")
    dump(root / "project.p2proj", {
        "format": "p2proj", "version": 2, "name": "Golden Fixture", "startupScene": "scenes/yard.p2scene",
        "budget": {"profile": "custom", "targetFps": 30, "sceneTriangles": 9000, "meshTriangles": 3000,
                   "textureBinds": 24, "transparentMeshes": 12, "overdraw": 3.0, "textureKiB": 1024,
                   "soundKiB": 512, "pakKiB": 4096, "eeReserveKiB": 3072},
        "id": "golden-fixture-v2"})

    asset(root, "tiles.tga", TILES, tga(128, 32, tile_pixel), format="indexed4")
    asset(root, "hero.png", HERO, png(64, 16, hero_pixel), format="auto")
    asset(root, "grid.tga", GRID, tga(32, 32, grid_pixel))
    asset(root, "pedestal.obj", PEDESTAL, PEDESTAL_OBJ)
    asset(root, "slab.obj", SLAB, SLAB_OBJ)
    asset(root, "crystal.glb", CRYSTAL, glb())
    asset(root, "blip.wav", BLIP, wav(0.08, 880))
    asset(root, "tune.wav", TUNE, wav(0.6, 220))

    dump(root / "scenes" / "yard.p2scene", yard())
    dump(root / "scenes" / "hall.p2scene", hall())

    prefab_root, prefab_child = entity_id(1000), entity_id(1001)
    dump(root / "prefabs" / "pickup.p2prefab", {
        "format": "p2scene", "version": 1, "name": "pickup", "clearColor": [24, 28, 48, 255], "entities": [
            {"id": prefab_root, "name": "Pickup", "components": {"transform2d": t2(0.0, 0.0)}},
            {"id": prefab_child, "name": "Shine", "parent": prefab_root, "components": {
                "transform2d": t2(0.0, -10.0), "spriteRenderer": sprite(BADGE, 8.0, 8.0, layer=2)}}]})


if __name__ == "__main__":
    main(Path(__file__).resolve().parent / "golden" / "project")
