// Arcade vehicles and tracks (M-046, contract C22) on the console: eight
// computer-driven cars race two laps of a walled test track after a countdown a
// script holds, watched by a chase camera. The finishing order and lap counts
// match the desktop's and the lap times are compared; a picture matches the
// editor's; no frame is late; the cost of the eight vehicles is measured; and
// the memory figures do not change.
//   node tests/emulator/vehicles.mjs <p2cook> <mercury-engine> <p2e_race_dump>
// Builds the runtime with its own script. Uses this worktree's private instance,
// which must be set up and stopped. Everything in the scene is made by this file.
// Times are emulator figures.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR, RUN_FILE, readJson} from '../../tools/emulator/lib.mjs';
import {H, W, decodePng, difference, emulatorArea, encodePng, resample} from './picture.mjs';
import {stageRuntime} from './stage.mjs';
import {fields} from './streams.mjs';

const [cook, editor, dump] = process.argv.slice(2);
assert(cook && editor && dump, 'Usage: node tests/emulator/vehicles.mjs <p2cook> <mercury-engine> <p2e_race_dump>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/vehicles-'));
console.log(root);

// --- The project --------------------------------------------------------------

const project = join(root, 'project');
execFileSync(cook, ['new', project, 'Race'], {stdio: ['ignore', 'ignore', 2]});
mkdirSync(join(project, 'scripts'), {recursive: true});
const id = n => 'c460000000' + n.toString(16).padStart(6, '0');
const CUBE = '0000000000000001', CHECKER = '0000000000000002';

// The countdown, and a line for every lap and finish.
writeFileSync(join(project, 'scripts/race.c'), `#include <stdio.h>
#include "p2e/game.h"

static void control(P2eWorld *w, int on)
{
    uint32_t e;
    for (e = 0; e < p2e_entity_count(w); e++) p2e_vehicle_control(w, e, on);
}

static void director_start(P2eWorld *w, P2eScript *self)
{
    control(w, 0);
    p2e_timer(w, self->entity, p2e_hash("go"), 8.0f, 0);
}

static void director_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    (void)self;
    if (e->name != p2e_hash("go")) return;
    control(w, 1);
    printf("P2E race go\\n");
}

static void report(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    const P2eVehicleState *s = p2e_vehicle(w, self->entity);
    if (!s) return;
    if (e->name == P2E_EVENT_LAP)
        printf("P2E race car=%u lap=%u time=%u\\n", (unsigned)self->entity, (unsigned)e->value, (unsigned)s->last_lap_steps);
    else if (e->name == P2E_EVENT_FINISH)
        printf("P2E race car=%u finish=%u place=%u\\n", (unsigned)self->entity, (unsigned)s->finish_steps, (unsigned)e->value);
}

P2E_EXPORT const P2eBehaviour p2e_behaviours[2] = {
    {.name = "race_director", .start = director_start, .event = director_event},
    {.name = "race_car", .event = report},
};
P2E_EXPORT const uint32_t p2e_behaviour_count = 2;
`);

const transform = (position, scale = [1, 1, 1], turn = 0) => ({position, rotation: [0, turn, 0], scale});
// The lap, from the line at the origin along -z.
const TRACK = [[0, 0], [0, -30], [8, -48], [28, -56], [48, -48], [56, -28], [56, 16], [48, 36], [28, 44], [8, 36],
  [0, 20]];
const CHECKPOINTS = [1, 3, 6, 8];
const COLOURS = [[230, 40, 40], [40, 110, 230], [240, 200, 30], [40, 190, 80], [200, 70, 210], [240, 130, 30],
  [60, 210, 220], [235, 235, 235]];
// Fastest in front, well apart, so the order does not hang on a step or two.
const SKILLS = [1.0, 0.91, 0.83, 0.76, 0.7, 0.64, 0.58, 0.52];

function scene({vehicles = true} = {}) {
  const entities = [];
  const entity = (n, name, components, extra) => entities.push({id: id(0x1000 + n), name, components, ...extra});
  const block = (n, name, position, size, color, extra = {}) => entity(n, name, {transform3d: transform(position, size),
    meshRenderer: {mesh: CUBE, texture: CHECKER, color: [...color, 255], fog: false, ...extra},
    collider: {shape: 'mesh'}});
  block(1, 'Ground', [28, -0.1, -6], [90, 0.2, 130], [120, 150, 110], {tiling: 4});
  block(2, 'West', [-10, 0.75, -6], [1, 1.5, 122], [200, 90, 80]);
  block(3, 'East', [66, 0.75, -6], [1, 1.5, 122], [200, 90, 80]);
  block(4, 'North', [28, 0.75, -66], [76, 1.5, 1], [200, 90, 80]);
  block(5, 'South', [28, 0.75, 54], [76, 1.5, 1], [200, 90, 80]);
  block(6, 'Island', [28, 0.75, -6], [28, 1.5, 56], [110, 110, 170]);
  TRACK.forEach(([x, z], n) => entity(0x20 + n, 'Point ' + n, {transform3d: transform([x, 0, z]),
    trackPoint: {number: n, halfWidth: 9, checkpoint: CHECKPOINTS.includes(n)}}));
  for (let n = 0; n < 8; n++) {
    const car = {transform3d: transform([n & 1 ? 2.5 : -2.5, 0.5, 3 + 4 * Math.floor(n / 2) + (n & 1) * 2], [1.4, 0.7, 2.2]),
      meshRenderer: {mesh: CUBE, color: [...COLOURS[n], 255]}};
    if (vehicles) {
      car.vehicle = {driver: 'computer', skill: SKILLS[n], topSpeed: 28};
      car.script = {behaviour: 'race_car'};
    }
    entity(0x40 + n, 'Car ' + n, car);
  }
  // Behind the last car of the grid, so the others are ahead of it.
  entity(0x60, 'Camera', {transform3d: transform([0, 6, 30]), camera: {fovY: 60, near: 0.1, far: 200},
    ...(vehicles && {chaseCamera: {target: id(0x1047), distance: 9, height: 5, stiffness: 5}})});
  if (vehicles) entity(0x61, 'Director', {transform3d: transform([0, 0, 0]), script: {behaviour: 'race_director'}});
  return JSON.stringify({format: 'p2scene', version: 1, name: 'Race', clearColor: [130, 170, 220, 255], laps: 2,
    environment: {ambient: [100, 100, 100, 255], sunDirection: [0.4, 0.8, 0.45], sunColor: [190, 190, 190, 255],
      fogColor: [130, 170, 220, 255], fogStart: 100, fogEnd: 100}, entities}, null, 1);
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

// The editor's picture of the grid, during the countdown.
function preview(name, args) {
  const out = join(root, name + '.png');
  const printed = execFileSync(editor, [join(project, 'project.p2proj'), '--screenshot', out, ...args],
    {stdio: ['ignore', 'pipe', 2], encoding: 'utf8'});
  const area = /^viewport (\d+) (\d+) (\d+) (\d+)/m.exec(printed)?.slice(1).map(Number);
  assert(area && area[2] >= W, `${name}: the editor did not report a usable viewport`);
  return resample(decodePng(out), area);
}
write({});
const desktop = preview('desktop', ['--game', '--play', '--frames', '240']);
preview('scene-view', ['--frames', '30']); // the gates, for a person to look at

const stage = join(root, 'stage');
stageRuntime(stage, project);
copyFileSync('runtime/ps2/staged.yaml', join(stage, 'ps2.yaml'));
const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
writeFileSync(join(root, 'build.log'), built);
assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');

// --- On the desktop -----------------------------------------------------------

const racing = pak('race', {});
// The script's countdown is not run by the dump, and does not change a lap time:
// the race clock starts when a car is given control.
const host = execFileSync(dump, [join(racing, 'GAME.PAK')], {encoding: 'utf8'});
writeFileSync(join(root, 'desktop-race.log'), host);

function results(lines) {
  const laps = new Map(), finish = [];
  for (const line of lines.filter(l => l.startsWith('P2E race car='))) {
    const f = fields(line);
    if (f.lap !== undefined) laps.set(`${f.car}/${f.lap}`, f.time);
    else finish.push({car: f.car, steps: f.finish, place: f.place});
  }
  return {laps, finish};
}
const expected = results(host.split(/\r?\n/));
assert.equal(expected.finish.length, 8, 'Not every car finished on the desktop');
assert.equal(expected.laps.size, 16);

// --- On the console -----------------------------------------------------------

const clean = text => text.split(/\r?\n/).map(line => line.replace(/^\[[^\]]*\]\s*/, ''));
async function run(name, directory, {shots = [], until, seconds}) {
  copyFileSync(join(stage, 'build/bin/game.elf'), join(directory, 'game.elf'));
  rmSync(log, {force: true});
  instance('launch', '--elf', join(directory, 'game.elf'));
  let text = '';
  const pictures = {};
  try {
    const deadline = Date.now() + seconds * 1000;
    let finished = false;
    while (!finished && Date.now() < deadline) {
      await delay(250);
      if (!existsSync(log)) continue;
      text = readFileSync(log, 'utf8');
      assert.doesNotMatch(text, /P2E ERROR|TLB Miss/);
      const lines = clean(text);
      const frame = Math.max(-1, ...lines.filter(l => l.startsWith('P2E render ')).map(l => fields(l).frame));
      for (const [label, at] of shots) {
        if (pictures[label] || frame < at) continue;
        const out = join(root, label + '.png');
        execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'tests/emulator/capture.ps1',
          '-ProcessId', String(readJson(RUN_FILE).pid), '-Out', out], {stdio: ['ignore', 2, 2]});
        const shot = decodePng(out);
        pictures[label] = resample(shot, emulatorArea(shot));
      }
      finished = until(lines, frame);
    }
    assert(finished, `${name}: not finished within ${seconds} s`);
  } finally {
    instance('stop');
    writeFileSync(join(root, name + '.log'), text);
  }
  return {lines: clean(text), pictures};
}

const perfAt = (lines, frame) => lines.some(l => l.startsWith('P2E perf ') && fields(l).frame >= frame);
const raced = await run('console', racing, {
  shots: [['console-grid', 240], ['console-racing', 900]],
  until: lines => results(lines).finish.length === 8 && perfAt(lines, 1800),
  seconds: 240,
});
const bare = await run('bare', pak('bare', {vehicles: false}), {until: lines => perfAt(lines, 1800), seconds: 90});

// The same finishing order and lap counts, and lap times near the desktop's.
const got = results(raced.lines);
assert(raced.lines.includes('P2E race go'), 'The countdown did not end');
assert.deepEqual(got.finish.map(f => f.car), expected.finish.map(f => f.car), 'The finishing order differs');
assert.deepEqual(got.finish.map(f => f.place), [1, 2, 3, 4, 5, 6, 7, 8]);
assert.deepEqual([...got.laps.keys()].sort(), [...expected.laps.keys()].sort(), 'The lap counts differ');
let worst = 0;
for (const [key, time] of expected.laps) {
  const apart = Math.abs(got.laps.get(key) - time);
  worst = Math.max(worst, apart / time);
  console.log(`car/lap ${key}: desktop ${time} console ${got.laps.get(key)} steps`);
}
console.log(`lap times differ by at most ${(worst * 100).toFixed(2)}%`);
assert(worst < 0.05, 'A lap time differs from the desktop by 5% or more');

// The picture matches, and would not without the cars.
const d = difference(desktop, raced.pictures['console-grid']);
console.log(`desktop/console mean ${d.mean.toFixed(2)} over24 ${d.far.toFixed(2)}%`);
encodePng(join(root, 'side-by-side.png'), W * 2, H, Buffer.concat(Array.from({length: H}, (_, y) => Buffer.concat(
  [desktop.subarray(y * W * 3, (y + 1) * W * 3), raced.pictures['console-grid'].subarray(y * W * 3, (y + 1) * W * 3)]))));
assert(d.mean < 6 && d.far < 5, 'The console differs from the desktop');

// Memory is set aside at load: nothing moves through the race.
const beats = raced.lines.filter(l => l.startsWith('P2E heartbeat ')).map(fields);
assert(beats.length >= 20);
for (const beat of beats.slice(2)) {
  assert.equal(beat.dropped, beats[1].dropped, 'Simulation steps were dropped');
  assert.equal(beat.heap, beats[1].heap);
  assert.equal(beat.arena, beats[1].arena);
  assert.equal(beat.textures, beats[1].textures);
}
const memory = raced.lines.filter(l => l.startsWith('P2E mem ')).map(l => /arena=\S+ pak=\S+/.exec(l)[0]);
assert(new Set(memory).size === 1, 'The memory figures changed: ' + [...new Set(memory)]);

// The cost, over the windows while all eight race.
function cost({lines}) {
  const windows = lines.filter(l => l.startsWith('P2E perf ')).map(fields).filter(f => f.frame >= 600 && f.frame <= 1800);
  assert(windows.length >= 5, 'Too few profile reports');
  const mean = key => Math.round(windows.reduce((sum, w) => sum + w[key], 0) / windows.length);
  return {work: mean('work_avg_us'), update: mean('update_us'), late: windows.reduce((sum, w) => sum + w.late, 0)};
}
const [racingCost, still] = [cost(raced), cost(bare)];
for (const [name, x] of [['8 vehicles racing', racingCost], ['the same without vehicles', still]])
  console.log(`${name}: work ${x.work} us, update ${x.update} us, ${x.late} late frames`);
const spent = racingCost.update - still.update;
assert.equal(racingCost.late, 0, 'A frame was late');
assert(spent > 0 && spent < 3000, 'Eight vehicles cost more than 3 ms of EE time');
console.log(`PASS vehicles: 8 cars raced 2 laps in the desktop's order, ${spent} us of EE time a frame, ` +
  `lap times within ${(worst * 100).toFixed(2)}%, picture mean ${d.mean.toFixed(2)}; emulator figures`);
