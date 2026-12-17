// Particles, sky and decals (M-045, contract C21) on the console: a scene with a
// sky, alpha, additive and canvas emitters at the 512 particle limit and a mark
// a script places on a wall, whose picture matches the editor's; what the
// particles cost a frame; and unchanged memory figures.
//   node tests/emulator/effects.mjs <p2cook> <mercury-engine>
// Builds the runtime with its own script. Uses this worktree's private instance,
// which must be set up and stopped. Everything in the scene is made by this file.
// Times are emulator figures: PCSX2 does not model what the GS takes to fill.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR, RUN_FILE, readJson} from '../../tools/emulator/lib.mjs';
import {H, W, decodePng, difference, emulatorArea, encodePng, resample} from './picture.mjs';
import {stageRuntime} from './stage.mjs';
import {fields} from './streams.mjs';

const [cook, editor] = process.argv.slice(2);
assert(cook && editor, 'Usage: node tests/emulator/effects.mjs <p2cook> <mercury-engine>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/effects-'));
console.log(root);

// --- The project --------------------------------------------------------------

function tga(width, height, pixel) {
  const out = Buffer.alloc(18 + width * height * 4);
  out[2] = 2;
  out.writeUInt16LE(width, 12);
  out.writeUInt16LE(height, 14);
  out[16] = 32;
  out[17] = 0x28;
  for (let y = 0; y < height; ++y)
    for (let x = 0; x < width; ++x) {
      const [r, g, b, a = 255] = pixel(x, y);
      out.set([b, g, r, a], 18 + (y * width + x) * 4);
    }
  return out;
}

const project = join(root, 'project');
execFileSync(cook, ['new', project, 'Effects'], {stdio: ['ignore', 'ignore', 2]});
mkdirSync(join(project, 'assets'), {recursive: true});
mkdirSync(join(project, 'scripts'), {recursive: true});
const id = n => 'c450000000' + n.toString(16).padStart(6, '0');
function add(file, bytes, n, meta = {}) {
  writeFileSync(join(project, 'assets', file), bytes);
  writeFileSync(join(project, 'assets', file + '.meta'), JSON.stringify({id: id(n), ...meta}));
  return id(n);
}
const CUBE = '0000000000000001', CHECKER = '0000000000000002', QUAD = '0000000000000005';

// A sky in flat steps: darker towards the top, ground below the horizon, a
// stripe every sixteenth of the way round and a sun ahead, a little to the left.
const sky = add('sky.tga', tga(512, 256, (x, y) => {
  if ((x - 236) ** 2 + (y - 96) ** 2 < 14 * 14) return [255, 240, 160];
  if (y >= 128) return (x >> 5) & 1 ? [90, 70, 50] : [110, 90, 60];
  const step = y >> 4;
  const colour = [40 + step * 18, 70 + step * 18, 150 + step * 12];
  return x % 32 < 6 ? [colour[0] + 40, colour[1] - 30, colour[2] - 60] : colour;
}), 0x10, {format: 'indexed8'});
// A round soft dot.
const dot = add('dot.tga', tga(32, 32, (x, y) => {
  const d = Math.hypot(x - 15.5, y - 15.5) / 15.5;
  return [255, 255, 255, Math.max(0, Math.min(255, Math.round((1 - d) * 340)))];
}), 0x11);
// A scorch mark: a dark ring and core on nothing.
const mark = add('mark.tga', tga(64, 64, (x, y) => {
  const d = Math.hypot(x - 31.5, y - 31.5) / 31.5;
  if (d > 1) return [0, 0, 0, 0];
  if (d > 0.7) return [20, 10, 10, 230];
  if (d > 0.4) return [230, 200, 60, 255];
  return [30, 15, 10, 255];
}), 0x12);

// The script: the first shot of a pool of marks, through the calls a game uses.
writeFileSync(join(project, 'scripts/effects.c'), `#include <stdio.h>
#include "p2e/game.h"

static void place(P2eWorld *w, P2eScript *self)
{
    const float origin[3] = {0.0f, 2.0f, 8.0f}, toward[3] = {-0.25f, 0.05f, -1.0f};
    P2eShot shot;
    uint32_t mark = P2E_NONE;
    (void)self;
    if (p2e_hitscan(w, origin, toward, 50.0f, P2E_NONE, &shot) == P2E_QUERY_HIT) mark = p2e_spawn(w, p2e_hash("mark"));
    if (mark == P2E_NONE || !p2e_place_on_surface(w, mark, shot.point, shot.normal, 0.05f))
        printf("P2E effects mark failed\\n");
    else
        printf("P2E effects mark placed\\n");
}

P2E_EXPORT const P2eBehaviour p2e_behaviours[1] = {{.name = "effects_mark", .start = place}};
P2E_EXPORT const uint32_t p2e_behaviour_count = 1;
`);
// Where the script puts it: the shot meets the wall's front at z = -2.75.
const MARK_AT = [-2.6875, 2.5375, -2.7];

const transform = (position, scale = [1, 1, 1]) => ({position, rotation: [0, 0, 0], scale});
const key = (time, offset) => ({time, offset, rotation: [0, 0, 0], scale: [1, 1, 1]});
const path = points => ({loop: false, autoplay: true, keys: points.map(([time, x, y]) => key(time, [x, y, 0]))});
// Particles that are born where their emitter passes and stay there unchanged,
// so the picture stops moving once every one is born.
const trail = (maximum, size, colour, extra = {}) => ({
  maximum, rate: 100, burst: 0, lifetime: 600, lifetimeVariation: 0, speed: 0, speedVariation: 0, spread: 0,
  gravity: 0, startSize: size, endSize: size, startColor: colour, endColor: colour, ...extra,
});
const zigzag = (width, height, seconds) =>
  path(Array.from({length: 9}, (_, i) => [seconds * i / 8, width * i / 8, i & 1 ? height : 0]));

// Variants: what is left out, or a load in place of the three trails.
function scene({script, without = [], stress = false, flat = false}) {
  const entities = [];
  const entity = (n, name, components, extra) => entities.push({id: id(0x1000 + n), name, components, ...extra});
  entity(1, 'Camera', {transform3d: transform([0, 2, 8]), camera: {fovY: 60, near: 0.1, far: 200}});
  // No fog on the floor: across its two large triangles the GS would spread fog
  // evenly over the screen and the editor over the distance.
  entity(2, 'Floor', {transform3d: transform([0, -0.1, 0], [30, 0.2, 30]),
    meshRenderer: {mesh: CUBE, texture: CHECKER, color: [170, 170, 170, 255], fog: false}});
  entity(3, 'Wall', {transform3d: transform([0, 2.5, -3], [10, 5, 0.5]),
    meshRenderer: {mesh: CUBE, texture: CHECKER, color: [255, 210, 180, 255]}, collider: {shape: 'mesh'}});
  const decal = {meshRenderer: {mesh: QUAD, texture: mark, color: [255, 255, 255, 255], blend: 'alpha'}};
  if (script) {
    entity(4, 'Mark', {transform3d: transform([0, 8, 0], [1.2, 1.2, 1]), ...decal}, {enabled: false, tag: 'mark'});
    entity(5, 'Marker', {transform3d: transform([0, 0, 0]), script: {behaviour: 'effects_mark'}});
  } else if (!without.includes('mark')) {
    entity(4, 'Mark', {transform3d: transform(MARK_AT, [1.2, 1.2, 1]), ...decal});
  }
  if (stress) {
    // All 512 at once, large, near the camera and hanging over the sides of the view.
    for (const [n, x] of [[10, -3.85], [11, 3.85]]) // the sides of the view at that depth
      entity(n, 'Cloud ' + n, {transform3d: transform([x, 2, 3]),
        particleEmitter: trail(256, 1.2, [255, 255, 255, 24], {texture: dot, rate: 0, burst: 256,
          speed: 0.02, speedVariation: 0.01, spread: 180, blend: n === 10 ? 'alpha' : 'additive'})});
  } else if (flat) { // all 512 on the canvas
    for (const [n, y] of [[10, 120], [11, 300]])
      entity(n, 'Sheet ' + n, {transform2d: {position: [80, y], rotation: 0, scale: [1, 1]}, keyframes: zigzag(480, 80, 2.4),
        particleEmitter: trail(256, 24, [255, 255, 255, 40], {texture: dot, rate: 120, blend: 'alpha'})});
  } else if (!without.includes('particles')) {
    entity(10, 'Embers', {transform3d: transform([-5, 0.5, 0]), keyframes: zigzag(10, 1, 2),
      particleEmitter: trail(200, 0.4, [255, 120, 40, 170], {blend: 'alpha'})});
    entity(11, 'Glow', {transform3d: transform([-5, 3.9, -1]), keyframes: zigzag(10, 0.9, 2),
      particleEmitter: trail(200, 0.7, [60, 130, 255, 150], {texture: dot, blend: 'additive'})});
    entity(12, 'Confetti', {transform2d: {position: [80, 385], rotation: 0, scale: [1, 1]},
      keyframes: zigzag(480, 36, 1.12),
      particleEmitter: trail(112, 10, [80, 255, 90, 210], {texture: dot, blend: 'alpha'})});
  }
  return JSON.stringify({format: 'p2scene', version: 1, name: 'Effects', clearColor: [255, 0, 255, 255],
    ...(!without.includes('sky') && {sky: {texture: sky, tint: [255, 255, 255, 255]}}),
    environment: {ambient: [90, 90, 90, 255], sunDirection: [0.4, 0.8, 0.45], sunColor: [200, 200, 200, 255],
      fogColor: [150, 160, 185, 255], fogStart: 7, fogEnd: 34},
    entities}, null, 1);
}

const manifest = JSON.parse(readFileSync(join(project, 'project.p2proj'), 'utf8'));
const write = options => writeFileSync(join(project, manifest.startupScene), scene(options));
function pak(name, options) {
  write(options);
  const directory = join(root, name);
  mkdirSync(directory, {recursive: true});
  const out = execFileSync(cook, ['cook', join(project, 'project.p2proj'), join(directory, 'GAME.PAK')],
    {encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe']});
  writeFileSync(join(directory, 'cook.log'), out);
  return directory;
}

// The editor's picture, well after the last particle is born.
function preview(name, options) {
  write(options);
  const out = join(root, name + '.png');
  const printed = execFileSync(editor,
    [join(project, 'project.p2proj'), '--screenshot', out, '--game', '--play', '--frames', '240'],
    {stdio: ['ignore', 'pipe', 2], encoding: 'utf8'});
  const area = /^viewport (\d+) (\d+) (\d+) (\d+)/m.exec(printed)?.slice(1).map(Number);
  assert(area && area[2] >= W, `${name}: the editor did not report a usable viewport`);
  return resample(decodePng(out), area);
}
const desktop = preview('desktop', {});
const lacking = Object.fromEntries(['particles', 'sky', 'mark'].map(what =>
  [what, preview('desktop-without-' + what, {without: [what]})]));

const report = execFileSync(cook, ['budget', join(project, 'project.p2proj')], {encoding: 'utf8'});
write({});
assert.match(execFileSync(cook, ['budget', join(project, 'project.p2proj')], {encoding: 'utf8'}),
  /Particles\s+512 of 512 in 3 of 16 emitters/, 'The budget does not count the particles: ' + report);

const stage = join(root, 'stage');
stageRuntime(stage, project);
copyFileSync('runtime/ps2/staged.yaml', join(stage, 'ps2.yaml'));
const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
writeFileSync(join(root, 'build.log'), built);
assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');

// --- On the console -----------------------------------------------------------

const clean = text => text.split(/\r?\n/).map(line => line.replace(/^\[[^\]]*\]\s*/, ''));
const LAST = 900; // 15 s
async function run(name, directory, shoot) {
  copyFileSync(join(stage, 'build/bin/game.elf'), join(directory, 'game.elf'));
  rmSync(log, {force: true});
  instance('launch', '--elf', join(directory, 'game.elf'));
  let text = '', picture;
  try {
    const deadline = Date.now() + 90000;
    let finished = false;
    while (!finished && Date.now() < deadline) {
      await delay(250);
      if (!existsSync(log)) continue;
      text = readFileSync(log, 'utf8');
      assert.doesNotMatch(text, /P2E ERROR|TLB Miss|mark failed/);
      const lines = clean(text);
      const frame = Math.max(-1, ...lines.filter(l => l.startsWith('P2E render ')).map(l => fields(l).frame));
      if (shoot && !picture && frame >= 420) {
        const out = join(root, name + '.png');
        execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'tests/emulator/capture.ps1',
          '-ProcessId', String(readJson(RUN_FILE).pid), '-Out', out], {stdio: ['ignore', 2, 2]});
        const shot = decodePng(out);
        picture = resample(shot, emulatorArea(shot));
      }
      finished = lines.some(l => l.startsWith('P2E perf ') && fields(l).frame >= LAST);
    }
    assert(finished, `${name}: not finished within 90 s`);
  } finally {
    instance('stop');
    writeFileSync(join(root, name + '.log'), text);
  }
  return {lines: clean(text), picture};
}

// Averages over the report windows after every particle is born.
function cost({lines}) {
  const windows = lines.filter(l => l.startsWith('P2E perf ')).map(fields).filter(f => f.frame >= 420);
  assert(windows.length >= 5, 'Too few profile reports');
  const mean = key => Math.round(windows.reduce((sum, w) => sum + w[key], 0) / windows.length);
  return {work: mean('work_avg_us'), update: mean('update_us'), submit: mean('submit_us'),
    gsWait: mean('gs_wait_us'), late: windows.reduce((sum, w) => sum + w.late, 0),
    triangles: mean('tris'), sprites: mean('sprites')};
}

const full = await run('console', pak('full', {script: true}), true);
const bare = await run('bare', pak('bare', {script: true, without: ['particles']}), false);
const stress = await run('stress', pak('stress', {script: true, stress: true}), true);
const canvas = await run('canvas', pak('canvas', {script: true, flat: true}), true);
assert(full.lines.includes('P2E effects mark placed'), 'The script did not place its mark');

// The picture matches, and would not if the sky, the particles or the mark were
// missing. The mark is small, so its own part of the picture is compared too.
function around(a, b, centre) {
  let sum = 0, n = 0;
  for (let y = centre[1] - 7; y <= centre[1] + 7; y++)
    for (let x = centre[0] - 7; x <= centre[0] + 7; x++)
      for (let k = 0; k < 3; k++, n++) sum += Math.abs(a[(y * W + x) * 3 + k] - b[(y * W + x) * 3 + k]);
  return sum / n;
}
const depth = 8 - MARK_AT[2], half = depth * Math.tan(Math.PI / 6);
const markPixel = [Math.round((1 + MARK_AT[0] / (half * 4 / 3)) * W / 2), Math.round((1 - (MARK_AT[1] - 2) / half) * H / 2)];
const d = difference(desktop, full.picture);
console.log(`desktop/console mean ${d.mean.toFixed(2)} over24 ${d.far.toFixed(2)}%, ` +
  `at the mark ${around(desktop, full.picture, markPixel).toFixed(2)}`);
encodePng(join(root, 'side-by-side.png'), W * 2, H, Buffer.concat(Array.from({length: H}, (_, y) =>
  Buffer.concat([desktop.subarray(y * W * 3, (y + 1) * W * 3), full.picture.subarray(y * W * 3, (y + 1) * W * 3)]))));
assert(d.mean < 6 && d.far < 5, 'The console differs from the desktop');
assert(around(desktop, full.picture, markPixel) < 12, 'The mark is not where the editor has it');
for (const what of ['particles', 'sky']) {
  const other = difference(lacking[what], full.picture);
  console.log(`without ${what}: mean ${other.mean.toFixed(2)} over24 ${other.far.toFixed(2)}%`);
  assert(other.mean >= 6 || other.far >= 5, `The comparison would not notice missing ${what}`);
}
const unmarked = around(lacking.mark, full.picture, markPixel);
console.log(`without the mark, at the mark: ${unmarked.toFixed(2)}`);
assert(unmarked > 25, 'The comparison would not notice a missing mark');

// Memory is set aside at load: nothing moves while particles are born and live.
for (const run of [full, stress, canvas]) {
  const beats = run.lines.filter(l => l.startsWith('P2E heartbeat ')).map(fields);
  assert(beats.length >= 12);
  for (const beat of beats.slice(2)) {
    assert.equal(beat.dropped, beats[1].dropped, 'Simulation steps were dropped');
    assert.equal(beat.heap, beats[1].heap);
    assert.equal(beat.arena, beats[1].arena);
    assert.equal(beat.textures, beats[1].textures);
  }
  const memory = run.lines.filter(l => l.startsWith('P2E mem ')).map(l => /arena=\S+ pak=\S+/.exec(l)[0]);
  assert(new Set(memory).size === 1, 'The memory figures changed: ' + [...new Set(memory)]);
}

const [a, b, c, e] = [cost(full), cost(bare), cost(stress), cost(canvas)];
for (const [name, x] of [['512 particles', a], ['no particles', b], ['512 large, over the sides', c], ['512 on the canvas', e]])
  console.log(`${name}: work ${x.work} us, update ${x.update} us, submit ${x.submit} us, gs wait ${x.gsWait} us, ` +
    `${x.triangles} triangles, ${x.sprites} sprites, ${x.late} late frames`);
const spent = (a.update + a.submit) - (b.update + b.submit);
const worst = (c.update + c.submit) - (b.update + b.submit);
const sheets = (e.update + e.submit) - (b.update + b.submit);
assert.equal(a.late + c.late + e.late, 0, 'A frame was late');
assert(spent > 0 && spent < 2000 && worst < 2000 && sheets < 2000, 'The particles cost more than 2 ms of EE time');
console.log(`PASS effects: 512 particles cost ${spent} us of EE time a frame, ${worst} us large and over the sides, ${sheets} us all on the canvas; ` +
  `picture mean ${d.mean.toFixed(2)}; emulator figures`);
