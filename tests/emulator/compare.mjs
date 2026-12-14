// Compare the PS2 picture of Relay Station with the desktop Game view from fixed
// viewpoints, and optionally with a second (EE-only) build.
//   node tests/emulator/compare.mjs <p2cook> <p2e_editor> <demo project dir> <game.elf> [ee-only game.elf]
// Uses this worktree's private instance, which must be set up and stopped.
// Spins and movers are stopped, so both sides show the same still scene.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { copyFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import zlib from 'node:zlib';
import { EMU_DIR, RUN_FILE, readJson } from '../../tools/emulator/lib.mjs';

const [cook, editor, demo, elf, eeElf] = process.argv.slice(2);
if (!cook || !editor || !demo || !elf)
  throw new Error('Usage: node tests/emulator/compare.mjs <p2cook> <p2e_editor> <demo dir> <game.elf> [ee game.elf]');

// Eye position and [pitch, yaw] in degrees.
const views = {
  start: {at: [0, 1.5, 4], look: [0, 0]},
  hall: {at: [0, 1.5, -13], look: [0, 0]},
  corner: {at: [6.5, 1.5, -13], look: [-8, 48]},
  coolant: {at: [-4.5, 1.5, -17.5], look: [-32, 8]},
  wall: {at: [5.62, 1.5, 1], look: [0, -55]},
  floor: {at: [0, 1.5, 4], look: [-74, 20]},
  lift: {at: [0.4, 1.5, -30.2], look: [-38, 0]},        // additive pad
  door: {at: [0.3, 1.5, -29], look: [14, 172]},         // large triangles close up
  // Camera planes pulled in, so the clipper cuts visible geometry.
  near: {at: [0, 1.5, 4], look: [-12, 18], camera: {near: 2.8}},
  far: {at: [6.5, 1.5, -13], look: [-6, 48], camera: {far: 11}},
  // Every material flag on quads of its own, which the demo does not all use.
  materials: {at: [0, 1.5, 4], look: [-4, 0], edit: addMaterials},
  // Two triangles 60 m wide, 2.5 m away: far past the guard band, and when
  // turned also through the near plane behind the eye.
  guard: {at: [0, 1.5, 4], look: [-6, 4], edit: scene => addWall(scene, 0)},
  guardTurned: {at: [0, 1.5, 4], look: [-6, 4], edit: scene => addWall(scene, 28)},
};

function addWall(scene, turn) {
  const renderer = name => scene.entities.find(e => e.name === name).components.meshRenderer;
  scene.entities.push({
    id: 'beef000000001000', name: 'Wide wall',
    components: {
      transform3d: {position: [0, 1.5, 1.5], rotation: [90, turn, 0], scale: [60, 1, 2.4]},
      meshRenderer: {mesh: renderer('Coolant').mesh, texture: renderer('Dock crate').texture,
        color: [255, 255, 255, 255],
        // The GS interpolates fog linearly on screen, the preview does not;
        // across one 60 m triangle that would hide what this view is for.
        fog: false},
    },
  });
}

function addMaterials(scene) {
  const renderer = name => scene.entities.find(e => e.name === name).components.meshRenderer;
  const panel = renderer('Coolant').mesh, cube = renderer('Bay door').mesh;
  const glow = renderer('Lift pad').texture, crate = renderer('Dock crate').texture;
  const stripes = renderer('Bay door').texture;
  let n = 0;
  const add = (at, rotation, scale, meshRenderer) => scene.entities.push({
    id: 'beef' + String(++n).padStart(12, '0'), name: 'Material ' + n,
    components: {transform3d: {position: at, rotation, scale}, meshRenderer},
  });
  const white = [255, 255, 255, 255], facing = [90, 0, 0], away = [-90, 0, 0], one = [1, 1, 1];
  add([-1.8, 2.0, 1], facing, one, {mesh: panel, texture: glow, color: white, blend: 'cutout'});
  add([-0.6, 2.0, 1], facing, one, {mesh: panel, texture: crate, color: [255, 255, 255, 128], blend: 'alpha'});
  add([0.6, 2.0, 1], facing, one, {mesh: panel, texture: glow, color: white, blend: 'additive'});
  add([1.8, 2.0, 1], away, one, {mesh: panel, texture: stripes, color: white, doubleSided: true});
  add([1.8, 0.8, 1], away, one, {mesh: panel, texture: stripes, color: white}); // culled
  add([-1.6, 0.7, 1], [20, 35, 10], [0.7, 0.3, 0.9],
    {mesh: cube, texture: stripes, color: [255, 180, 120, 255], lighting: 'lit'});
  add([-0.4, 0.7, 1], [15, 30, 0], [0.6, 0.6, 0.6],
    {mesh: cube, texture: '0000000000000000', color: [200, 80, 40, 160], blend: 'alpha'});
  add([0.7, 0.7, 1], [15, -30, 0], [0.6, 0.6, 0.6], {mesh: cube, texture: crate, color: white, fog: false});
  add([0.5, 2.0, -9], facing, [3, 1, 3], {mesh: panel, texture: crate, color: white, fog: false});
}

function decodePng(file) {
  const data = readFileSync(file);
  let at = 8, width, height, channels, idat = [];
  while (at < data.length) {
    const length = data.readUInt32BE(at), type = data.toString('latin1', at + 4, at + 8);
    const body = data.subarray(at + 8, at + 8 + length);
    if (type === 'IHDR') {
      width = body.readUInt32BE(0);
      height = body.readUInt32BE(4);
      assert(body[8] === 8 && (body[9] === 2 || body[9] === 6) && body[12] === 0, 'Unsupported PNG');
      channels = body[9] === 6 ? 4 : 3;
    } else if (type === 'IDAT') idat.push(body);
    at += 12 + length;
  }
  const raw = zlib.inflateSync(Buffer.concat(idat)), stride = width * channels;
  const out = Buffer.alloc(stride * height);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (stride + 1)];
    for (let x = 0; x < stride; x++) {
      const a = x >= channels ? out[y * stride + x - channels] : 0;
      const b = y ? out[(y - 1) * stride + x] : 0;
      const c = y && x >= channels ? out[(y - 1) * stride + x - channels] : 0;
      let p = 0;
      if (filter === 1) p = a;
      else if (filter === 2) p = b;
      else if (filter === 3) p = (a + b) >> 1;
      else if (filter === 4) {
        const e = a + b - c, pa = Math.abs(e - a), pb = Math.abs(e - b), pc = Math.abs(e - c);
        p = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
      }
      out[y * stride + x] = (raw[y * (stride + 1) + 1 + x] + p) & 255;
    }
  }
  const pixel = (x, y) => {
    const i = y * stride + x * channels;
    return [out[i], out[i + 1], out[i + 2]];
  };
  return {width, height, pixel};
}

function encodePng(file, width, height, rgb) {
  const table = Int32Array.from({length: 256}, (_, n) => {
    for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1;
    return n;
  });
  const chunk = (type, body) => {
    const bytes = Buffer.concat([Buffer.from(type, 'latin1'), body]);
    let crc = -1;
    for (const b of bytes) crc = table[(crc ^ b) & 255] ^ (crc >>> 8);
    const out = Buffer.alloc(bytes.length + 8);
    out.writeUInt32BE(body.length, 0);
    bytes.copy(out, 4);
    out.writeUInt32BE((crc ^ -1) >>> 0, bytes.length + 4);
    return out;
  };
  const header = Buffer.alloc(13);
  header.writeUInt32BE(width, 0);
  header.writeUInt32BE(height, 4);
  header.set([8, 2, 0, 0, 0], 8);
  const raw = Buffer.alloc((width * 3 + 1) * height);
  for (let y = 0; y < height; y++) rgb.copy(raw, y * (width * 3 + 1) + 1, y * width * 3, (y + 1) * width * 3);
  writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    chunk('IHDR', header), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
}

const same = (a, b) => a[0] === b[0] && a[1] === b[1] && a[2] === b[2];

// PCSX2 pillarboxes the picture in pure black between its menu and status bars.
function emulatorArea(image) {
  const middle = image.height >> 1, black = [0, 0, 0];
  let x0 = 0, x1 = image.width - 1;
  while (x0 < x1 && same(image.pixel(x0, middle), black)) x0++;
  while (x1 > x0 && same(image.pixel(x1, middle), black)) x1--;
  assert(x0 > 8, 'Expected black bars beside the picture');
  // Start-up messages can cover one bar, so take the taller reading of the two.
  let y0 = middle, y1 = middle;
  for (const column of [x0 - 4, x1 + 4]) {
    let top = middle, bottom = middle;
    while (top > 0 && same(image.pixel(column, top - 1), black)) top--;
    while (bottom < image.height - 1 && same(image.pixel(column, bottom + 1), black)) bottom++;
    y0 = Math.min(y0, top);
    y1 = Math.max(y1, bottom);
  }
  return [x0, y0, x1 - x0 + 1, y1 - y0 + 1];
}

// The editor's viewport image, inside a panel of one flat colour.
function editorArea(image) {
  const panel = image.pixel(240, 300), differs = (x, y) => !same(image.pixel(x, y), panel);
  let x0 = 240, x1 = 958, y0 = 66, y1 = 570;
  while (x0 < x1 && !differs(x0, 300)) x0++;
  while (x1 > x0 && !differs(x1, 300)) x1--;
  while (y0 < y1 && !differs(x0 + 2, y0)) y0++;
  while (y1 > y0 && !differs(x0 + 2, y1)) y1--;
  return [x0, y0, x1 - x0 + 1, y1 - y0 + 1];
}

// Box-average an area down to half the 640x448 design canvas.
const W = 320, H = 224;
function resample(image, [left, top, width, height]) {
  const out = Buffer.alloc(W * H * 3);
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      const sum = [0, 0, 0];
      let n = 0;
      for (let v = Math.floor(y * height / H); v < Math.floor((y + 1) * height / H); v++) {
        for (let u = Math.floor(x * width / W); u < Math.floor((x + 1) * width / W); u++) {
          const p = image.pixel(left + u, top + v);
          for (let k = 0; k < 3; k++) sum[k] += p[k];
          n++;
        }
      }
      for (let k = 0; k < 3; k++) out[(y * W + x) * 3 + k] = sum[k] / Math.max(n, 1);
    }
  }
  return out;
}

function difference(a, b) {
  let total = 0, far = 0;
  for (let i = 0; i < a.length; i += 3) {
    let worst = 0;
    for (let k = 0; k < 3; k++) {
      const d = Math.abs(a[i + k] - b[i + k]);
      total += d;
      worst = Math.max(worst, d);
    }
    if (worst > 24) far++;
  }
  return {mean: total / a.length, far: 100 * far / (a.length / 3)};
}

const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {stdio: ['ignore', 'ignore', 2]});
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');

async function capture(directory, image) {
  rmSync(log, {force: true});
  instance('launch', '--elf', join(directory, 'game.elf'));
  try {
    const deadline = Date.now() + 30000;
    let line;
    while (!line && Date.now() < deadline) {
      await delay(250);
      if (!existsSync(log)) continue;
      const text = readFileSync(log, 'utf8');
      assert.doesNotMatch(text, /P2E ERROR/);
      line = [...text.matchAll(/P2E render frame=(\d+) .*/g)].find(m => Number(m[1]) >= 120)?.[0];
    }
    assert(line, 'No render line within 30 s');
    execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'tests/emulator/capture.ps1',
      '-ProcessId', String(readJson(RUN_FILE).pid), '-Out', image], {stdio: ['ignore', 2, 2]});
    return line.trim();
  } finally {
    instance('stop');
  }
}

const root = resolve(mkdtempSync('runtime/ps2/build/compare-'));
const scene = JSON.parse(readFileSync(join(demo, 'scenes/main.p2scene'), 'utf8'));
for (const entity of scene.entities) {
  // Movers stay, for the switch that names one, but go nowhere.
  if (entity.components.spin) entity.components.spin.degreesPerSecond = [0, 0, 0];
  if (entity.components.mover) entity.components.mover.offset = [0, 0, 0];
}
const results = [];
for (const [name, view] of Object.entries(views)) {
  const out = join(root, name);
  mkdirSync(join(out, 'scenes'), {recursive: true});
  cpSync(join(demo, 'assets'), join(out, 'assets'), {recursive: true});
  copyFileSync(join(demo, 'project.p2proj'), join(out, 'project.p2proj'));
  const test = structuredClone(scene);
  const player = test.entities.find(e => e.name === 'Player').components.transform3d;
  player.position = view.at;
  player.rotation = [view.look[0], view.look[1], 0];
  Object.assign(test.entities.find(e => e.name === 'Player').components.camera, view.camera);
  view.edit?.(test);
  writeFileSync(join(out, 'scenes/main.p2scene'), JSON.stringify(test));
  execFileSync(cook, ['cook', join(out, 'project.p2proj'), join(out, 'GAME.PAK')], {stdio: ['ignore', 'ignore', 2]});
  execFileSync(editor, [join(out, 'project.p2proj'), '--screenshot', join(out, 'ref.png'), '--game'], {stdio: ['ignore', 'ignore', 2]});
  const reference = decodePng(join(out, 'ref.png'));
  const images = [resample(reference, editorArea(reference))];
  const result = {name};
  for (const [label, build] of [['vu', elf], ['ee', eeElf]]) {
    if (!build) continue;
    copyFileSync(build, join(out, 'game.elf'));
    const png = join(out, label + '.png');
    result[label + 'Log'] = await capture(out, png);
    const shot = decodePng(png);
    images.push(resample(shot, emulatorArea(shot)));
    result[label] = difference(images[0], images.at(-1));
  }
  if (eeElf) result.vuVsEe = difference(images[1], images[2]);
  // Preview, console build(s), then the difference of the first build times 4.
  images.push(Buffer.from(images[0].map((v, i) => Math.min(255, Math.abs(v - images[1][i]) * 4))));
  const sheet = Buffer.alloc(W * images.length * H * 3);
  images.forEach((image, n) => {
    for (let y = 0; y < H; y++) image.copy(sheet, (y * images.length + n) * W * 3, y * W * 3, (y + 1) * W * 3);
  });
  encodePng(join(root, name + '.png'), W * images.length, H, sheet);
  results.push(result);
  const show = d => `mean ${d.mean.toFixed(2)} over24 ${d.far.toFixed(2)}%`;
  console.log(name, 'preview/console', show(result.vu), eeElf ? `| preview/ee ${show(result.ee)} | console/ee ${show(result.vuVsEe)}` : '');
  console.log('  ', result.vuLog);
  if (eeElf) console.log('  ', result.eeLog);
}
// Filtering, per-vertex interpolation and rounding differ; missing or wrong
// geometry does not fit under these limits.
for (const r of results) {
  assert(r.vu.mean < 6 && r.vu.far < 5, `${r.name}: console differs from the preview`);
  if (r.vuVsEe) assert(r.vuVsEe.mean < 1 && r.vuVsEe.far < 0.5, `${r.name}: VU1 and EE pictures differ`);
}
console.log('PASS viewpoints match;', root);
