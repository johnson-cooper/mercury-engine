// Run from the repository root with this worktree's private PCSX2 instance stopped.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, cpSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {capture, decodePng, emulatorArea, same} from './picture.mjs';

const [cook, vu, ee] = process.argv.slice(2);
assert(cook && vu && ee, 'Usage: node tests/emulator/indexed.mjs <p2cook> <game.elf> <EE-only game.elf>');
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/indexed-'));
console.log(root);
const original = join(root, 'rgba32'), indexed = join(root, 'auto');
const run = (...args) => execFileSync(cook, args, {stdio: ['ignore', 'ignore', 2]});
run('new', original, 'Palette tests');
mkdirSync(join(original, 'assets'), {recursive: true});
const scenePath = join(original, 'scenes/main.p2scene');
const scene = JSON.parse(readFileSync(scenePath));
const camera = scene.entities.find(e => e.name === 'Camera');
camera.components.transform3d.position = [0, 0, 4];
camera.components.transform3d.rotation = [0, 0, 0];
scene.entities = [camera];
const white = [255, 255, 255, 255];
const id = i => (0x1000 + i).toString(16).padStart(16, '0');

// Top-left origin BGRA TGA. Distinct colours across group and nibble
// boundaries, including transparent, translucent and opaque texels.
function image(width, height, colors, seed) {
  const bytes = Buffer.alloc(18 + width * height * 4);
  bytes[2] = 2;
  bytes.writeUInt16LE(width, 12);
  bytes.writeUInt16LE(height, 14);
  bytes[16] = 32;
  bytes[17] = 0x28;
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const i = (x + y * (width + 7)) % colors;
      bytes.set([i * 47 + seed * 13, i * 31 + seed * 53, i * 79 + seed * 7,
        [0, 72, 124, 128, 176, 225, 255, 255][i % 8]], 18 + (y * width + x) * 4);
    }
  }
  return bytes;
}

// Six T4 and eight T8 CLUTs use 38 blocks, crossing a palette page.
// Include narrow, tall multi-page maps and an IMAGE transfer spanning packets.
const maps = [
  [8, 8], [16, 16], [32, 256], [64, 64], [128, 128], [256, 256],
  [8, 8], [16, 16], [32, 128], [64, 64], [128, 64], [256, 64], [512, 128], [8, 256],
];
for (const [i, [width, height]] of maps.entries()) {
  const name = join(original, 'assets', i + '.tga');
  writeFileSync(name, image(width, height, i < 6 ? 16 : 256, i));
  writeFileSync(name + '.meta', JSON.stringify({id: id(i), format: 'rgba32'}));
  scene.entities.push({id: id(100 + i), name: 'Sprite ' + i, components: {
    transform2d: {position: [62 + 86 * (i % 7), i < 7 ? 72 : 376], rotation: i % 3 ? 0 : 14},
    spriteRenderer: {texture: id(i), color: white, size: [74, 88], layer: i},
  }});
}
for (const [i, map] of [0, 12, 5, 6].entries()) {
  scene.entities.push({id: id(200 + i), name: 'Cube ' + i, components: {
    transform3d: {position: [(i - 1.5) * 1.38, 0, 0], rotation: [12, 16, 0], scale: [1, 1, 1]},
    meshRenderer: {mesh: '0000000000000001', texture: id(map), color: white, blend: i < 2 ? 'cutout' : 'alpha'},
  }});
}
writeFileSync(scenePath, JSON.stringify(scene));
cpSync(original, indexed, {recursive: true});
for (const i of maps.keys()) {
  const file = join(indexed, 'assets', i + '.tga.meta');
  writeFileSync(file, JSON.stringify({...JSON.parse(readFileSync(file)), format: 'auto'}));
}

// Verify the cooker actually selected the intended formats and compute
// residency independently of the renderer.
function cookProject(dir) {
  const file = join(dir, 'GAME.PAK');
  run('cook', join(dir, 'project.p2proj'), file);
  const pak = readFileSync(file);
  let pages = 0, blocks = 0;
  const seen = new Set();
  for (let i = 0; i < pak.readUInt32LE(8); ++i) {
    const entry = pak.readUInt32LE(16) + 24 * i;
    if (pak.readUInt32LE(entry + 8) !== 3) continue;
    const index = Number(pak.readBigUInt64LE(entry)) - 0x1000;
    const offset = pak.readUInt32LE(entry + 12);
    const [width, height, psm] = [8, 12, 16].map(d => pak.readUInt32LE(offset + d));
    assert.deepEqual([width, height], maps[index]);
    assert.equal(psm, dir === original ? 0 : index < 6 ? 20 : 19);
    pages += Math.ceil(width / (psm ? 128 : 64)) * Math.ceil(height / (psm === 20 ? 128 : psm ? 64 : 32));
    blocks += psm === 20 ? 1 : psm ? 4 : 0;
    seen.add(index);
  }
  assert.equal(seen.size, maps.length);
  return {tex: pages * 8192, clut: Math.ceil(blocks / 32) * 8192};
}

const sizes = [cookProject(original), cookProject(indexed)];
console.log('CT32 and auto GS bytes', sizes);
for (const [path, elf] of [['vu1', vu], ['ee', ee]]) {
  let reference, area;
  for (const [variant, dir] of [original, indexed].entries()) {
    copyFileSync(elf, join(dir, 'game.elf'));
    const png = join(dir, path + '.png');
    const {render, log} = await capture(dir, png);
    assert(render.includes('path=' + path + ' '));
    assert.match(render, /meshes=4 .*tris_out=[1-9]/);
    const perf = log.match(/P2E perf .+/g).at(-1);
    assert(perf.includes(' sprites=14 ') && perf.includes(' binds=18 '), perf);
    assert(perf.includes(' tex_upload_bytes=0 tex_bytes=' + sizes[variant].tex + ' clut_bytes=' + sizes[variant].clut), perf);
    const shot = decodePng(png);
    const [left, top, width, height] = emulatorArea(shot);
    if (!reference) {
      reference = shot;
      area = [left, top, width, height];
      continue;
    }
    assert.deepEqual([left, top, width, height], area);
    let differences = 0;
    const colors = new Set();
    for (let y = top; y < top + height; y++) {
      for (let x = left; x < left + width; x++) {
        const pixel = shot.pixel(x, y);
        if (!same(pixel, reference.pixel(x, y))) differences++;
        if (colors.size < 1000) colors.add(pixel[0] << 16 | pixel[1] << 8 | pixel[2]);
      }
    }
    assert(colors.size >= 1000, 'Unexpectedly flat image');
    assert.equal(differences, 0, path + ': differing viewport pixels ' + differences);
    console.log('PASS', path, width * height, 'identical RGB pixels, T4 and T8, 8 through 512 texels');
  }
}
