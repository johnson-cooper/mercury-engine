// A model with several textures (M-043, contract C19): the PS2 picture of its
// atlas against the desktop Game view, in full colour and in 8-bit indexed.
//   node tests/emulator/atlas.mjs <p2cook> <mercury-engine> [game.elf]
// Without an ELF it builds the runtime template first. Uses this worktree's
// private instance, which must be set up and stopped. The model and its images
// are made by this file.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {H, W, capture, decodePng, difference, emulatorArea, encodePng, resample} from './picture.mjs';
import {stageRuntime} from './stage.mjs';

let [cook, editor, elf] = process.argv.slice(2);
assert(cook && editor, 'Usage: node tests/emulator/atlas.mjs <p2cook> <mercury-engine> [game.elf]');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/atlas-'));
console.log(root);

if (!elf) {
  const stage = join(root, 'stage');
  stageRuntime(stage);
  copyFileSync('runtime/ps2/staged.yaml', join(stage, 'ps2.yaml'));
  const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
  writeFileSync(join(root, 'build.log'), built);
  assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');
  elf = join(stage, 'build/bin/game.elf');
}

// An uncompressed 32-bit TGA, top row first, from a colour per texel.
function tga(width, height, color) {
  const out = Buffer.alloc(18 + width * height * 4);
  out[2] = 2;
  out.writeUInt16LE(width, 12);
  out.writeUInt16LE(height, 14);
  out[16] = 32;
  out[17] = 0x28;
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const [r, g, b] = color(x, y);
      out.set([b, g, r, 255], 18 + (y * width + x) * 4);
    }
  }
  return out;
}

// Patterns of broad shapes, so that the two filters can agree. Each has its own
// colours, and its own shape, so that a swapped or turned cell shows.
const images = [
  tga(64, 64, (x, y) => y % 16 < 3 || (x + (Math.floor(y / 16) % 2) * 16) % 32 < 3 ? [225, 215, 195] : [170, 60, 40]),
  tga(64, 64, (x, y) => Math.max(Math.abs(x - 31.5), Math.abs(y - 31.5)) % 16 < 8 ? [40, 150, 70] : [200, 235, 150]),
  tga(128, 32, (x, y) => (x + y * 2) % 48 < 24 ? [30, 70, 190] : [120, 190, 240]),
  // Four quadrants: the only place where red is top left.
  tga(32, 32, (x, y) => y < 16 ? (x < 16 ? [230, 30, 30] : [240, 240, 240]) : (x < 16 ? [30, 30, 30] : [200, 60, 220])),
];

// Flat panels facing the camera, one per material; the last has no image and
// takes the white cell with its base colour.
const panels = [
  {image: 0, at: [-1.45, 1.05, 0], size: [2.7, 1.95]},
  {image: 1, at: [1.45, 1.05, 0], size: [2.7, 1.95]},
  {image: 2, at: [-1.45, -1.05, 0], size: [2.7, 1.95]},
  {image: 3, at: [1.45, -1.05, 0], size: [2.7, 1.95]},
  {image: null, at: [0, 0, 0.1], size: [0.9, 0.7], factor: [0.9, 0.75, 0.05, 1]},
];

function model() {
  const chunks = [], bufferViews = [], accessors = [];
  let length = 0;
  const view = bytes => {
    bufferViews.push({buffer: 0, byteOffset: length, byteLength: bytes.length});
    const padded = Buffer.concat([bytes, Buffer.alloc((4 - bytes.length % 4) % 4)]);
    chunks.push(padded);
    length += padded.length;
    return bufferViews.length - 1;
  };
  const accessor = (values, type, extra = {}) => {
    accessors.push({bufferView: view(Buffer.from(new Float32Array(values).buffer)), componentType: 5126,
      count: values.length / (type === 'VEC3' ? 3 : 2), type, ...extra});
    return accessors.length - 1;
  };
  const materials = [], primitives = [];
  for (const [n, p] of panels.entries()) {
    const [x, y, z] = p.at, [w, h] = [p.size[0] / 2, p.size[1] / 2];
    const corners = [[-w, -h, 0, 1], [w, -h, 1, 1], [w, h, 1, 0], [-w, -h, 0, 1], [w, h, 1, 0], [-w, h, 0, 0]];
    const POSITION = accessor(corners.flatMap(c => [x + c[0], y + c[1], z]), 'VEC3',
      {min: [x - w, y - h, z], max: [x + w, y + h, z]});
    const TEXCOORD_0 = accessor(corners.flatMap(c => [c[2], c[3]]), 'VEC2');
    materials.push({pbrMetallicRoughness: {baseColorFactor: p.factor ?? [1, 1, 1, 1],
      ...(p.image !== null && {baseColorTexture: {index: p.image}})}});
    primitives.push({attributes: {POSITION, TEXCOORD_0}, material: n});
  }
  const gltfImages = images.map(bytes => ({bufferView: view(bytes), mimeType: 'image/png'}));
  const document = {
    asset: {version: '2.0'}, scene: 0, scenes: [{nodes: [0]}], nodes: [{mesh: 0}], meshes: [{primitives}],
    materials, textures: images.map((_, source) => ({source})), images: gltfImages,
    accessors, bufferViews, buffers: [{byteLength: length}],
  };
  let text = JSON.stringify(document);
  text += ' '.repeat((4 - text.length % 4) % 4);
  const header = Buffer.alloc(20);
  header.write('glTF', 0, 'latin1');
  header.writeUInt32LE(2, 4);
  header.writeUInt32LE(12 + 8 + text.length + 8 + length, 8);
  header.writeUInt32LE(text.length, 12);
  header.write('JSON', 16, 'latin1');
  const chunk = Buffer.alloc(8);
  chunk.writeUInt32LE(length, 0);
  chunk.write('BIN\0', 4, 'latin1');
  return Buffer.concat([header, Buffer.from(text, 'latin1'), chunk, ...chunks]);
}

const assetId = 'a71a500000000001';
const scene = {
  format: 'p2scene', version: 1, name: 'Atlas', entities: [
    {id: 'a71a500000000101', name: 'Camera',
      components: {transform3d: {position: [0, 0, 4], rotation: [0, 0, 0], scale: [1, 1, 1]},
        camera: {fovY: 60, near: 0.1, far: 50}}},
    {id: 'a71a500000000102', name: 'Panels',
      components: {transform3d: {position: [0, 0, 0], rotation: [0, 0, 0], scale: [1, 1, 1]},
        meshRenderer: {mesh: assetId, texture: '0000000000000000', color: [255, 255, 255, 255], fog: false}}},
  ],
};

// Where each panel's quarters are in the resampled 320x224 picture.
function probes(panel) {
  const half = Math.tan(Math.PI / 6) * (4 - panel.at[2]); // half the visible height
  const out = [];
  for (const [u, v] of [[0.2, 0.2], [0.8, 0.2], [0.2, 0.8], [0.8, 0.8]]) {
    const x = panel.at[0] + (u - 0.5) * panel.size[0], y = panel.at[1] + (0.5 - v) * panel.size[1];
    out.push([Math.round((x / (half * 4 / 3) + 1) * W / 2), Math.round((1 - y / half) * H / 2)]);
  }
  return out;
}

// The mean colour of a small square, which smooths what filtering differs on.
function patch(image, [cx, cy]) {
  const sum = [0, 0, 0];
  for (let y = cy - 4; y <= cy + 4; y++)
    for (let x = cx - 4; x <= cx + 4; x++)
      for (let k = 0; k < 3; k++) sum[k] += image[(y * W + x) * 3 + k];
  return sum.map(v => v / 81);
}

const results = [];
for (const format of ['rgba32', 'indexed8']) {
  const out = join(root, format);
  execFileSync(cook, ['new', out, 'Atlas']);
  mkdirSync(join(out, 'assets'), {recursive: true});
  writeFileSync(join(out, 'assets/panels.glb'), model());
  writeFileSync(join(out, 'assets/panels.glb.meta'), JSON.stringify({id: assetId, format}));
  const manifest = JSON.parse(readFileSync(join(out, 'project.p2proj'), 'utf8'));
  writeFileSync(join(out, manifest.startupScene), JSON.stringify(scene));
  const budget = execFileSync(cook, ['budget', join(out, 'project.p2proj')], {encoding: 'utf8'});
  writeFileSync(join(out, 'budget.txt'), budget);
  execFileSync(cook, ['cook', join(out, 'project.p2proj'), join(out, 'GAME.PAK')], {stdio: ['ignore', 'ignore', 2]});
  const printed = execFileSync(editor, [join(out, 'project.p2proj'), '--screenshot', join(out, 'ref.png'), '--game'],
    {stdio: ['ignore', 'pipe', 2], encoding: 'utf8'});
  const area = /^viewport (\d+) (\d+) (\d+) (\d+)/m.exec(printed)?.slice(1).map(Number);
  assert(area && area[2] >= W, `${format}: the editor did not report a usable viewport`);
  const preview = resample(decodePng(join(out, 'ref.png')), area);
  copyFileSync(elf, join(out, 'game.elf'));
  const {render} = await capture(out, join(out, 'vu.png'));
  const shot = decodePng(join(out, 'vu.png'));
  const shown = resample(shot, emulatorArea(shot));
  const d = difference(preview, shown);

  const sheet = Buffer.alloc(W * 3 * H * 3);
  const times4 = Buffer.from(preview.map((v, i) => Math.min(255, Math.abs(v - shown[i]) * 4)));
  [preview, shown, times4].forEach((image, n) => {
    for (let y = 0; y < H; y++) image.copy(sheet, (y * 3 + n) * W * 3, y * W * 3, (y + 1) * W * 3);
  });
  encodePng(join(root, format + '.png'), W * 3, H, sheet);

  console.log(format, `preview/console mean ${d.mean.toFixed(2)} over24 ${d.far.toFixed(2)}%`);
  console.log('  ', render);
  results.push({format, d, preview, shown});
}

for (const {format, d, preview, shown} of results) {
  assert(d.mean < 6 && d.far < 5, `${format}: console differs from the preview`);
  // A wrong cell or a missing texture in one small part would hardly move the
  // mean: look at each panel itself.
  let worst = 0;
  for (const [n, panel] of panels.entries()) {
    if (panel.image === null) continue;
    for (const at of probes(panel)) {
      const a = patch(preview, at), b = patch(shown, at);
      const off = Math.max(...a.map((v, k) => Math.abs(v - b[k])));
      worst = Math.max(worst, off);
      assert(off < 16, `${format}: panel ${n} differs at ${at}: preview ${a.map(Math.round)}, console ${b.map(Math.round)}`);
    }
  }
  // And that the pictures are the textures: the quadrant panel's four colours,
  // and the white cell tinted by its base colour in the middle.
  const expected = [[230, 30, 30], [240, 240, 240], [30, 30, 30], [200, 60, 220]];
  probes(panels[3]).forEach((at, i) => {
    for (const [side, image] of [['preview', preview], ['console', shown]]) {
      const seen = patch(image, at);
      assert(seen.every((v, k) => Math.abs(v - expected[i][k]) < 20),
        `${format}: ${side} quadrant ${i} is ${seen.map(Math.round)}, not ${expected[i]}`);
    }
  });
  const middle = patch(shown, [W / 2, H / 2]);
  assert(middle[0] > 200 && middle[1] > 180 && middle[2] < 110, `${format}: the untextured panel is ${middle.map(Math.round)}`);
  console.log(`   panels agree within ${worst.toFixed(1)} of 255`);
}
console.log('PASS atlas pictures match;', root);
