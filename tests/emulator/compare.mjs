// Compare the PS2 picture of Relay Station with the desktop Game view from fixed
// viewpoints, and optionally with a second (EE-only) build.
//   node tests/emulator/compare.mjs <p2cook> <p2e_editor> <demo project dir> <game.elf> [ee-only game.elf]
//   node tests/emulator/compare.mjs <p2cook> <p2e_editor> --menu
// Uses this worktree's private instance, which must be set up and stopped.
// Spins and movers are stopped, so both sides show the same still scene.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { copyFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import zlib from 'node:zlib';
import { EMU_DIR, RUN_FILE, readJson } from '../../tools/emulator/lib.mjs';
import { capture, decodePng, emulatorArea } from './picture.mjs';
import { stageRuntime } from './stage.mjs';

const [cook, editor, demo, elf, eeElf] = process.argv.slice(2);
const menu = demo === '--menu';
if (!cook || !editor || (!menu && (!demo || !elf)))
  throw new Error('Supply p2cook and the editor, followed by --menu or <demo dir> <game.elf> [ee game.elf]');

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
  // Cooked font text: wrap, both other alignments, a line break and UTF-8.
  text: {at: [0, 1.5, 4], look: [0, 0], edit: addText, ink: true},
};

function addText(scene, out) {
  const font = 'beef00000000f000';
  copyFileSync('tests/fixtures/fonts/Roboto-Medium.ttf', join(out, 'assets/Roboto-Medium.ttf'));
  writeFileSync(join(out, 'assets/Roboto-Medium.ttf.meta'), JSON.stringify({id: font}));
  const add = (id, position, text) => scene.entities.push({
    id, name: id,
    components: {
      transform2d: {position, rotation: 0, scale: [1, 1]},
      // A colour nothing else in the scene has, so the letters can be found.
      text: {font, color: [255, 0, 255, 255], layer: 101, world: false, ...text},
    },
  });
  add('beef000000002000', [110, 80],
    {text: 'Cooked text: Caf\u00e9 \u201cwraps\u201d and centres each line', size: 48, wrapWidth: 420, alignment: 1});
  add('beef000000002001', [620, 280], {text: 'Right aligned\nWAVE Toy {c}/{t}', size: 44, alignment: 2});
}

// Where the letters are. A mean over the whole picture would hardly notice text
// that moved or lost a line.
const magenta = (image, i) => image[i] > 140 && image[i + 1] < 100 && image[i + 2] > 140;
// The sample's menu highlight. The gold title above it is greener.
const orange = (image, i) => image[i] > 140 && image[i + 1] > 60 && image[i + 1] < 175 && image[i + 2] < 100;

// The rows of the two menu items in the half-size picture, without the title.
const itemRows = image => image.subarray(100 * W * 3, 145 * W * 3);

function inkOverlap(a, b, ink = magenta) {
  let preview = 0, shown = 0, both = 0;
  for (let i = 0; i < a.length; i += 3) {
    const inA = ink(a, i), inB = ink(b, i);
    preview += inA;
    shown += inB;
    both += inA && inB;
  }
  return {preview, shown, overlap: both / Math.max(preview + shown - both, 1)};
}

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

// The 2D menu emits draw telemetry and has no mesh render telemetry.
async function captureMenu(directory, image) {
  const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
  assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
  const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
  rmSync(log, {force: true});
  instance('launch', '--elf', join(directory, 'game.elf'));
  try {
    const deadline = Date.now() + 30000;
    while (Date.now() < deadline) {
      await delay(250);
      if (!existsSync(log)) continue;
      const contents = readFileSync(log, 'utf8');
      assert.doesNotMatch(contents, /P2E ERROR/);
      const draw = [...contents.matchAll(/P2E draw frame=(\d+) scene=0 .*/g)].find(m => Number(m[1]) >= 120);
      if (!draw) continue;
      execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'tests/emulator/capture.ps1',
        '-ProcessId', String(readJson(RUN_FILE).pid), '-Out', image], {stdio: ['ignore', 2, 2]});
      writeFileSync(join(directory, 'pcsx2.log'), contents);
      return draw[0].trim();
    }
    throw new Error('No title draw line within 30 seconds');
  } finally {
    instance('stop');
  }
}

mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/compare-'));
console.log(root);
let scene, menuElf;
if (menu) {
  const project = join(root, 'menu'), stage = join(root, 'stage');
  execFileSync(cook, ['new', project, 'Lantern Keeper', 'gameplay']);
  stageRuntime(stage, project);
  copyFileSync('runtime/ps2/staged.yaml', join(stage, 'ps2.yaml'));
  const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
  writeFileSync(join(root, 'build.log'), built);
  assert.doesNotMatch(built, /\bwarning:/i, 'The menu build has warnings');
  menuElf = join(stage, 'build/bin/game.elf');
} else {
  scene = JSON.parse(readFileSync(join(demo, 'scenes/main.p2scene'), 'utf8'));
  for (const entity of scene.entities) {
    // Movers stay, for the switch that names one, but go nowhere.
    if (entity.components.spin) entity.components.spin.degreesPerSecond = [0, 0, 0];
    if (entity.components.mover) entity.components.mover.offset = [0, 0, 0];
  }
}
const results = [];
for (const [name, view] of Object.entries(menu ? {menu: {ink: true}} : views)) {
  const out = join(root, name);
  if (!menu) {
    mkdirSync(join(out, 'scenes'), {recursive: true});
    cpSync(join(demo, 'assets'), join(out, 'assets'), {recursive: true});
    copyFileSync(join(demo, 'project.p2proj'), join(out, 'project.p2proj'));
    const test = structuredClone(scene);
    const player = test.entities.find(e => e.name === 'Player').components.transform3d;
    player.position = view.at;
    player.rotation = [view.look[0], view.look[1], 0];
    Object.assign(test.entities.find(e => e.name === 'Player').components.camera, view.camera);
    view.edit?.(test, out);
    writeFileSync(join(out, 'scenes/main.p2scene'), JSON.stringify(test));
  }
  execFileSync(cook, ['cook', join(out, 'project.p2proj'), join(out, 'GAME.PAK')], {stdio: ['ignore', 'ignore', 2]});
  const printed = execFileSync(editor, [join(out, 'project.p2proj'), '--screenshot', join(out, 'ref.png'), '--game',
    ...(menu ? ['--play', '--frames', '120'] : [])],
    {stdio: ['ignore', 'pipe', 2], encoding: 'utf8'});
  const area = /^viewport (\d+) (\d+) (\d+) (\d+)/m.exec(printed)?.slice(1).map(Number);
  assert(area && area[2] >= W, `${name}: the editor did not report a usable viewport`);
  const reference = decodePng(join(out, 'ref.png'));
  const images = [resample(reference, area)];
  const result = {name};
  for (const [label, build] of [['vu', menu ? menuElf : elf], ['ee', eeElf]]) {
    if (!build) continue;
    copyFileSync(build, join(out, 'game.elf'));
    const png = join(out, label + '.png');
    result[label + 'Log'] = menu ? await captureMenu(out, png) : (await capture(out, png)).render;
    const shot = decodePng(png);
    images.push(resample(shot, emulatorArea(shot)));
    result[label] = difference(images[0], images.at(-1));
    if (view.ink) result[label + 'Ink'] = menu ? inkOverlap(itemRows(images[0]), itemRows(images.at(-1)), orange)
      : inkOverlap(images[0], images.at(-1));
    if (menu) {
      // New Game starts at y=230 on the 448-pixel canvas. The next item is at
      // y=262. Both captures must show the highlight in the first row and not the second.
      for (const image of [images[0], images.at(-1)]) {
        const blank = Buffer.alloc(image.length);
        const firstRow = image.subarray(113 * W * 3, 125 * W * 3);
        const items = itemRows(image);
        const firstInk = inkOverlap(firstRow, blank.subarray(0, firstRow.length), orange).preview;
        assert(firstInk > 45 && firstInk === inkOverlap(items, blank.subarray(0, items.length), orange).preview,
          'Expected only New Game to be highlighted');
      }
    }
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
  if (view.ink) console.log('   letters', JSON.stringify(result.vuInk), JSON.stringify(result.eeInk ?? ''));
  if (eeElf) console.log('  ', result.eeLog);
}
// Filtering, per-vertex interpolation and rounding differ; missing or wrong
// geometry does not fit under these limits.
for (const r of results) {
  assert(r.vu.mean < 6 && r.vu.far < 5, `${r.name}: console differs from the preview`);
  if (r.vuVsEe) assert(r.vuVsEe.mean < 1 && r.vuVsEe.far < 0.5, `${r.name}: VU1 and EE pictures differ`);
  // The small bitmap label has one-pixel strokes in the resampled image.
  // Different sampling along those edges affects overlap more than for the
  // larger cooked-font fixture. The menu also checks which row contains ink.
  for (const ink of [r.vuInk, r.eeInk])
    if (ink) assert(ink.preview > (menu ? 45 : 1000) && ink.overlap > (menu ? 0.55 : 0.7),
      `${r.name}: the letters differ from the preview`);
}
console.log('PASS viewpoints match;', root);
