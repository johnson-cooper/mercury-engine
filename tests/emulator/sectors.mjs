// World sectors (M-044, contract C20) on the console: a camera path through three
// sectors with two slots while music streams, with no late frame while a sector
// loads, pictures that match the desktop's, unchanged memory figures, and a
// damaged sector that the game survives. The path also runs from a disc image,
// where a read takes long enough for anything waiting on it to show.
//   node tests/emulator/sectors.mjs <p2cook> <mercury-engine> [game.elf]
// Without an ELF it builds the runtime template first. Uses this worktree's
// private instance, which must be set up and stopped. The level is made by this
// file. Times are emulator figures.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR, RUN_FILE, readJson} from '../../tools/emulator/lib.mjs';
import {W, decodePng, difference, emulatorArea, resample} from './picture.mjs';
import {stageRuntime} from './stage.mjs';
import {fields, wav} from './streams.mjs';

let [cook, editor, elf] = process.argv.slice(2);
assert(cook && editor, 'Usage: node tests/emulator/sectors.mjs <p2cook> <mercury-engine> [game.elf]');
const musicDelay = Number(process.env.P2E_MUSIC_DELAY_MS ?? 0), trace = process.env.P2E_STALL_TRACE === '1';
assert(Number.isInteger(musicDelay) && musicDelay >= 0 && musicDelay <= 1000, 'P2E_MUSIC_DELAY_MS is 0 to 1000');
assert(!elf || (!musicDelay && !trace), 'The timing settings build their own ELF');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/sectors-'));
console.log(root);

if (!elf) {
  const stage = join(root, 'stage');
  stageRuntime(stage);
  const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
  writeFileSync(join(stage, 'ps2.yaml'), timing(stage, yaml));
  const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
  writeFileSync(join(root, 'build.log'), built);
  assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');
  elf = join(stage, 'build/bin/game.elf');
}

// Test settings (sectors_timing.c): a delayed music start moves the music's reads
// against the loads, and the trace says what a late frame waited for.
function timing(stage, yaml) {
  const defines = [], wraps = [];
  if (musicDelay || trace) wraps.push('audio_scene');
  if (musicDelay) defines.push('P2E_TEST_MUSIC_DELAY_US=' + musicDelay * 1000);
  if (trace) {
    defines.push('P2E_TEST_STALL_TRACE');
    wraps.push('sectors_update', 'renderer_frame', 'memory_report', 'probe_update', 'audio_update',
      'fioWrite', 'fioRead', 'sceSifCallRpc');
  }
  if (!defines.length) return yaml;
  copyFileSync('tests/emulator/sectors_timing.c', join(stage, 'ps2/ee/sectors_timing.c'));
  assert(yaml.includes('debug: true') && yaml.includes('ldflags: ['), 'Update the flags for the current template');
  return yaml.replace('debug: true', `debug: true\n    defines: [${defines.join(', ')}]`)
    .replace('ldflags: [', 'ldflags: [' + wraps.map(w => `"-Wl,--wrap=${w}", `).join(''));
}

// --- The level ----------------------------------------------------------------

// Broad checks, so that the two filters can agree.
function tga(size, a, b, step) {
  const out = Buffer.alloc(18 + size * size * 4);
  out[2] = 2;
  out.writeUInt16LE(size, 12);
  out.writeUInt16LE(size, 14);
  out[16] = 32;
  out[17] = 0x28;
  for (let y = 0; y < size; ++y)
    for (let x = 0; x < size; ++x) {
      const [r, g, blue] = (Math.floor(x / step) ^ Math.floor(y / step)) & 1 ? a : b;
      out.set([blue, g, r, 255], 18 + (y * size + x) * 4);
    }
  return out;
}

// A flat grid facing +z: n * n * 6 vertices.
function grid(n) {
  let out = '';
  for (let y = 0; y <= n; ++y)
    for (let x = 0; x <= n; ++x) out += `v ${2 * x / n - 1} ${2 * y / n - 1} 0\nvt ${x / n} ${y / n}\n`;
  for (let y = 0; y < n; ++y)
    for (let x = 0; x < n; ++x) {
      const a = y * (n + 1) + x + 1, c = a + n + 1;
      out += `f ${a}/${a} ${a + 1}/${a + 1} ${c + 1}/${c + 1} ${c}/${c}\n`;
    }
  return out;
}

const project = join(root, 'project');
execFileSync(cook, ['new', project, 'Sectors'], {stdio: ['ignore', 'ignore', 2]});
mkdirSync(join(project, 'assets'), {recursive: true});
const id = n => 'c200000000' + n.toString(16).padStart(6, '0');
function add(file, bytes, n, meta = {}) {
  writeFileSync(join(project, 'assets', file), bytes);
  writeFileSync(join(project, 'assets', file + '.meta'), JSON.stringify({id: id(n), ...meta}));
  return id(n);
}

const transform = (position, scale = [1, 1, 1]) => ({position, rotation: [0, 0, 0], scale});
const entities = [];
const entity = (n, name, components, parent) => {
  entities.push({id: id(0x1000 + n), name, components, ...(parent && {parent})});
  return id(0x1000 + n);
};
// The path: rest in A, to C, back to A, to C again; A and C are each loaded twice
// over, and the two slots are never enough for all three.
const keys = [[0, 0], [6, 0], [10, 40], [12, 40], [16, 0], [18, 0], [22, 40]]
  .map(([time, x]) => ({time, offset: [x, 0, 0], rotation: [0, 0, 0], scale: [1, 1, 1]}));
entity(1, 'Camera', {transform3d: transform([0, 0, 8]), camera: {fovY: 60, near: 0.1, far: 60},
  keyframes: {loop: false, autoplay: true, keys}});

// The floor is the scene's: built-in cube and checker, in no sector.
entity(2, 'Floor', {transform3d: transform([20, -3.2, -2], [60, 0.2, 6]),
  meshRenderer: {mesh: '0000000000000001', texture: '0000000000000002', color: [255, 255, 255, 255], fog: false}});

const colours = [[[220, 60, 40], [250, 200, 80]], [[40, 180, 70], [180, 240, 160]], [[40, 80, 210], [150, 200, 250]]];
colours.forEach(([a, b], i) => {
  const name = 'abc'[i];
  const wall = add(`wall-${name}.tga`, tga(256, a, b, 32), 0x10 + i);
  const badge = add(`badge-${name}.tga`, tga(128, b, a, 16), 0x20 + i, {format: 'indexed8'});
  const big = add(`big-${name}.obj`, grid(44 - i), 0x30 + i);
  const small = add(`small-${name}.obj`, grid(12 + i), 0x40 + i);
  const sector = entity(0x10 + i, 'Sector ' + name.toUpperCase(),
    {transform3d: transform([20 * i, 0, 0]), sector: {halfSize: [6, 6, 12], margin: 16}});
  entity(0x20 + i, 'Wall ' + name, {transform3d: transform([-1.6, 0, 0], [2.2, 2.2, 1]),
    meshRenderer: {mesh: big, texture: wall, color: [255, 255, 255, 255], fog: false}}, sector);
  entity(0x30 + i, 'Badge ' + name, {transform3d: transform([2.4, 0.4 * (i - 1), 0.5], [1.5, 1.5, 1]),
    meshRenderer: {mesh: small, texture: badge, color: [255, 255, 255, 255], fog: false}}, sector);
});
// Long enough to stream: the sectors share the device with it.
const music = add('long.wav', wav(22050, 40, 70), 0x50);

const manifest = JSON.parse(readFileSync(join(project, 'project.p2proj'), 'utf8'));
writeFileSync(join(project, manifest.startupScene), JSON.stringify(
  {format: 'p2scene', version: 1, name: 'Sectors', clearColor: [16, 16, 24, 255], music, entities}));
const budget = execFileSync(cook, ['budget', join(project, 'project.p2proj')], {encoding: 'utf8'});
writeFileSync(join(root, 'budget.txt'), budget);
assert.match(budget, /sector/i, 'The budget does not show the sectors');
const pak = join(project, 'GAME.PAK');
execFileSync(cook, ['cook', join(project, 'project.p2proj'), pak], {stdio: ['ignore', 'ignore', 2]});
const bytes = readFileSync(pak);

// The desktop's picture: of the start view, and of the path's end.
function preview(name, frames) {
  const out = join(root, name + '.png');
  const args = [join(project, 'project.p2proj'), '--screenshot', out, '--game'];
  if (frames) args.push('--play', '--frames', String(frames));
  const printed = execFileSync(editor, args, {stdio: ['ignore', 'pipe', 2], encoding: 'utf8'});
  const area = /^viewport (\d+) (\d+) (\d+) (\d+)/m.exec(printed)?.slice(1).map(Number);
  assert(area && area[2] >= W, `${name}: the editor did not report a usable viewport`);
  return resample(decodePng(out), area);
}
const END_FRAME = 1500; // 25 s: the path has ended
const desktop = {start: preview('desktop-start'), end: preview('desktop-end', END_FRAME)};
assert(difference(desktop.start, desktop.end).mean > 6, 'The two views should show different sectors');

// --- On the console -----------------------------------------------------------

const clean = text => text.split(/\r?\n/).map(line => line.replace(/^\[[^\]]*\]\s*/, ''));

// Runs the game until `done(lines)`, calling `watch` on the way.
async function run(name, seconds, done, watch, boot = ['--elf', join(project, 'game.elf')]) {
  rmSync(log, {force: true});
  instance('launch', ...boot);
  let text = '';
  try {
    const deadline = Date.now() + seconds * 1000;
    let finished = false;
    while (!finished && Date.now() < deadline) {
      await delay(250);
      if (!existsSync(log)) continue;
      text = readFileSync(log, 'utf8');
      assert.doesNotMatch(text, /P2E ERROR|TLB Miss/);
      const lines = clean(text);
      if (watch) watch(lines);
      finished = done(lines);
    }
    assert(finished, `${name}: not finished within ${seconds} s`);
  } finally {
    instance('stop');
    writeFileSync(join(root, name + '.log'), text);
  }
  return clean(text);
}

const rendered = lines => Math.max(-1, ...lines.filter(l => l.startsWith('P2E render ')).map(l => fields(l).frame));
function capture(name) {
  const out = join(root, name + '.png');
  execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'tests/emulator/capture.ps1',
    '-ProcessId', String(readJson(RUN_FILE).pid), '-Out', out], {stdio: ['ignore', 2, 2]});
  const shot = decodePng(out);
  return resample(shot, emulatorArea(shot));
}

copyFileSync(elf, join(project, 'game.elf'));
const shown = {};
const lines = await run('path', 90, l => Boolean(shown.end), l => {
  const frame = rendered(l);
  if (!shown.start && frame >= 60) shown.start = capture('console-start');
  else if (shown.start && !shown.end && frame >= END_FRAME) shown.end = capture('console-end');
});

const all = prefix => lines.filter(l => l.startsWith(prefix)).map(fields);
console.log(lines.filter(l => /P2E (sector|sectors|texture)/.test(l)).join('\n'));
assert.doesNotMatch(lines.join('\n'), /P2E sector failed/);
const [set] = all('P2E sectors ');
assert(set && set.count === 3 && set.slots === 2 && set.slot_bytes > 100000, 'Unexpected slots');
const loads = all('P2E sector load '), releases = all('P2E sector release ');
assert.deepEqual(loads.map(l => l.sector), [0, 1, 2, 0, 2], 'Unexpected loads');
assert.deepEqual(releases.map(l => l.sector), [0, 2, 0], 'Unexpected releases');
for (const load of loads.slice(1)) {
  assert(load.frames >= 1, 'A load during play takes frames');
  assert.equal(load.late, 0, 'A frame was late while a sector loaded');
  assert(load.bytes <= set.slot_bytes);
}

const beats = all('P2E heartbeat ');
assert(beats.length > 15 && beats.at(-1).frame >= END_FRAME - 60);
for (const beat of beats.slice(1)) {
  assert.equal(beat.dropped, beats[0].dropped, 'Simulation steps were dropped');
  assert(beat.frame_us < 17500, `A frame took ${beat.frame_us} us`);
  assert.equal(beat.textures, beats[1].textures);
  assert.equal(beat.heap, beats[1].heap);
  assert.equal(beat.arena, beats[1].arena);
}
const memory = lines.filter(l => l.startsWith('P2E mem ')).map(l => /arena=\S+ pak=\S+/.exec(l)[0]);
assert(memory.length > 15 && new Set(memory).size === 1, 'The memory figures changed: ' + [...new Set(memory)]);
const audio = all('P2E audio ').at(-1);
assert(audio && audio.starts === 1 && audio.underruns === 0 && audio.read_errors === 0, 'The music was disturbed');

for (const view of ['start', 'end']) {
  const d = difference(desktop[view], shown[view]);
  console.log(`${view}: desktop/console mean ${d.mean.toFixed(2)} over24 ${d.far.toFixed(2)}%`);
  assert(d.mean < 6 && d.far < 5, `${view}: the console differs from the desktop`);
}
const us = loads.slice(1).map(l => l.us);
console.log(`PASS path: ${loads.length} loads, ${releases.length} releases, no late frame; ` +
  `${Math.round(set.slot_bytes / 1024)} KiB slots, loads in ${Math.min(...us)}..${Math.max(...us)} us ` +
  `over ${Math.min(...loads.slice(1).map(l => l.frames))}..${Math.max(...loads.slice(1).map(l => l.frames))} frames, ` +
  `start view in ${loads[0].us} us; ${memory[0]}`);

// --- From a disc ----------------------------------------------------------------

const iso = join(root, 'game.iso');
execFileSync(cook, ['export', join(project, 'project.p2proj'), iso, '--elf', elf], {stdio: ['ignore', 'ignore', 2]});
const disc = await run('disc', 90, l => rendered(l) >= END_FRAME, undefined, ['--iso', iso]);
console.log(disc.filter(l => l.startsWith('P2E sector load ')).join('\n'));
assert(disc.some(l => /^P2E boot cdrom0:\\?GAME\.ELF;1 device=disc$/.test(l)), 'Not booted as a disc');
const read = disc.filter(l => l.startsWith('P2E sector load ')).map(fields);
assert.deepEqual(read.map(l => l.sector), [0, 1, 2, 0, 2], 'Unexpected loads from the disc');
for (const load of read.slice(1)) assert.equal(load.late, 0, 'A frame was late while a sector loaded from the disc');
const played = disc.filter(l => l.startsWith('P2E audio ')).map(fields).at(-1);
assert(played && played.underruns === 0 && played.read_errors === 0, 'The music was disturbed on the disc');
console.log(`PASS disc: loads in ${Math.max(...read.slice(1).map(l => l.us))} us at most, no late frame`);

// --- A damaged sector ---------------------------------------------------------

// One batch sphere of a mesh in sector B's group shrinks to nothing.
const u32 = at => bytes.readUInt32LE(at);
const count = u32(8), table = u32(16);
let group, damaged = false;
for (let i = 0; i < count; ++i) {
  const at = table + i * 24;
  if (u32(at + 8) !== 1) continue; // the scene
  const scene = u32(at + 12), sectors = scene + u32(scene + 40 + 8 * 27 + 4);
  assert.equal(u32(scene + 40 + 8 * 27), 3);
  group = [u32(sectors + 32 + 20), u32(sectors + 32 + 24)];
}
for (let i = 0; i < count && !damaged; ++i) {
  const at = table + i * 24, offset = u32(at + 12);
  if (u32(at + 8) !== 2 || offset < group[0] || offset >= group[0] + group[1]) continue;
  bytes.writeFloatLE(0, offset + u32(offset + 32) + 12);
  damaged = true;
}
assert(damaged, 'No mesh in sector B');
writeFileSync(pak, bytes);

const after = await run('damaged', 90, l => {
  const failed = l.findIndex(x => x.startsWith('P2E sector failed '));
  return failed >= 0 && l.slice(failed).some(x => /^P2E sector load sector=2 /.test(x)) &&
    l.slice(failed).filter(x => x.startsWith('P2E heartbeat ')).length >= 8;
});
console.log(after.filter(l => /P2E sector /.test(l)).join('\n'));
const failures = after.filter(l => l.startsWith('P2E sector failed '));
assert(failures.every(l => /sector=1 .*retries=2: its data is damaged/.test(l)), failures.join('\n'));
assert(!after.some(l => /^P2E sector load sector=1 /.test(l)), 'The damaged sector must stay unloaded');
console.log('PASS damaged: the sector stays unloaded after 3 tries and the game goes on');
console.log('PASS sectors;', root);
