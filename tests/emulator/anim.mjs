// Animation events, attachment sockets and root motion on the console (M-040,
// contract C18): events in the same steps as on the host, attached entities and
// root motion within a tolerance of it, and what the three add to a step.
//   node tests/emulator/anim.mjs <p2cook> <p2e_anim_dump>
// Uses this worktree's private instance, which must be set up and stopped.
// Times are PCSX2's, not a console's.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {copyFileSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {character} from '../fixtures/skin/generate.mjs';
import {run} from './diagnostics.mjs';
import {stageRuntime} from './stage.mjs';

const [cook, dump] = process.argv.slice(2);
assert(cook && dump, 'Usage: node tests/emulator/anim.mjs <p2cook> <p2e_anim_dump>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
mkdirSync('runtime/ps2/build', {recursive: true});
mkdirSync(join(EMU_DIR, 'pcsx2/memcards'), {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/anim-'));
console.log(root);

const stage = join(root, 'stage');
const scripts = join(root, 'behaviours');
mkdirSync(join(scripts, 'scripts'), {recursive: true});
copyFileSync('tests/emulator/anim.c', join(scripts, 'scripts/anim.c'));
stageRuntime(stage, scripts);
copyFileSync('tests/emulator/anim_wrap.c', join(stage, 'ps2/ee/anim_test.c'));
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('debug: true') && yaml.includes('ldflags: ['), 'Update the flags for the current template');
const wraps = ['p2e_world_update', 'p2e_skins_advance', 'p2e_skin_joint'].map(w => `"-Wl,--wrap=${w}", `).join('');
writeFileSync(join(stage, 'ps2.yaml'), yaml
  .replace('debug: true', 'debug: true\n    defines: [P2E_PROFILE=1]')
  .replace('ldflags: [', 'ldflags: [' + wraps));
const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
writeFileSync(join(root, 'build.log'), built);
assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');

const transform = (position = [0, 0, 0], rotation = [0, 0, 0], scale = [1, 1, 1]) => ({position, rotation, scale});
const cube = '0000000000000001';
const assetId = 'c0400000000000a1';
let entityNumber = 0;
const id = () => 'c04000000000' + String(++entityNumber).padStart(4, '0');
const prop = (name, parent, joint, at, extra = {}) => ({
  id: id(), name, parent, ...extra,
  components: {
    transform3d: at, meshRenderer: {mesh: cube, texture: '0000000000000000', color: [255, 255, 255, 255], lighting: 'lit'},
    ...(joint && {socket: {joint}}),
  },
});
const camera = quiet => ({
  id: id(), name: 'Camera',
  components: {
    transform3d: transform([0, 1.5, 8]), camera: {fovY: 60, near: 0.1, far: 50},
    script: {behaviour: 'anim-driver', params: [quiet, 0, 0, 0]},
  },
});

function project(name, gltf, entities) {
  const folder = join(root, name);
  execFileSync(cook, ['new', folder, 'Animation']);
  const manifest = JSON.parse(readFileSync(join(folder, 'project.p2proj')));
  mkdirSync(join(folder, 'assets'), {recursive: true});
  writeFileSync(join(folder, 'assets/character.gltf'), JSON.stringify(gltf.document));
  if (gltf.bin) writeFileSync(join(folder, 'assets/travelling.bin'), gltf.bin);
  writeFileSync(join(folder, 'assets/character.gltf.meta'), JSON.stringify({id: assetId}));
  writeFileSync(join(folder, manifest.startupScene),
    JSON.stringify({format: 'p2scene', version: 1, name: 'Animation', entities}));
  const run = join(folder, 'run');
  mkdirSync(run);
  const cooked = spawnSync(cook, ['cook', join(folder, 'project.p2proj'), join(run, 'GAME.PAK')],
    {stdio: ['ignore', 'ignore', 'pipe'], encoding: 'utf8'});
  for (const line of cooked.stderr.split(/\r?\n/).filter(Boolean)) console.error(line);
  assert.equal(cooked.status, 0, cooked.stderr);
  copyFileSync(join(stage, 'build/bin/game.elf'), join(run, 'game.elf'));
  return {run, pak: join(run, 'GAME.PAK'), elf: join(run, 'game.elf')};
}

// The committed character, with two clips that move its hips along.
function travelling() {
  const document = JSON.parse(readFileSync('tests/fixtures/skin/character.gltf', 'utf8'));
  const hips = document.nodes.findIndex(n => n.name === 'hips');
  const chunks = [];
  let length = 0;
  const add = (values, type, count) => {
    const bytes = Buffer.from(new Float32Array(values).buffer);
    document.bufferViews.push({buffer: document.buffers.length, byteOffset: length, byteLength: bytes.length});
    chunks.push(bytes);
    length += bytes.length;
    document.accessors.push({bufferView: document.bufferViews.length - 1, componentType: 5126, count, type});
    return document.accessors.length - 1;
  };
  const clip = (name, times, moves, turns) => {
    const input = add(times, 'SCALAR', times.length);
    Object.assign(document.accessors[input], {min: [times[0]], max: [times.at(-1)]});
    const samplers = [{input, output: add(moves, 'VEC3', times.length)}];
    const channels = [{sampler: 0, target: {node: hips, path: 'translation'}}];
    if (turns) {
      samplers.push({input, output: add(turns, 'VEC4', times.length)});
      channels.push({sampler: 1, target: {node: hips, path: 'rotation'}});
    }
    document.animations.push({name, samplers, channels});
  };
  clip('stride', [0, 0.5, 1], [0.2, 2, 0.4, 0.6, 2.3, 1.4, 0.4, 2, 2.4], [0, 0, 0, 1, 0, 0.25881905, 0, 0.96592583, 0, 0, 0, 1]);
  clip('sprint', [0, 0.5], [0, 2, 0, -0.2, 2, 2]);
  document.buffers.push({byteLength: length, uri: 'travelling.bin'});
  return {document, bin: Buffer.concat(chunks)};
}

const event = (clip, time, name) => ({clip, time, name});
const skinned = (name, tag, at, skin, extra = {}) => ({
  id: id(), name, tag,
  components: {
    transform3d: at, meshRenderer: {mesh: assetId, texture: '0000000000000000', color: [255, 255, 255, 255], lighting: 'lit'},
    skin: {autoplay: true, loop: true, speed: 1, ...skin},
    script: {behaviour: 'anim-hero', params: [extra.quiet ?? 0, 0, 0, 0]},
  },
});

const float = hex => Buffer.from(hex, 'hex').readFloatBE(0);
const results = {};

// Agreement: the same calls on the console and on the host.
{
  const hero = skinned('Hero', 'anim-hero', transform([-1, 0.25, 0], [0, 30, 0], [1.5, 1.5, 1.5]), {
    clip: 'idle',
    events: [event('idle', 0, 'start'), event('idle', 0.5, 'half'), event('idle', 2, 'end'), event('walk', 0, 'stepping'),
      event('walk', 0.25, 'foot'), event('walk', 1, 'lap'), event('wave', 0.75, 'hit'), event('wave', 1.5, 'done')],
  });
  const runner = skinned('Runner', 'anim-runner', transform([2, 0, -1], [0, 90, 0]), {
    clip: 'stride', rootMotion: true, events: [event('stride', 0.5, 'left'), event('sprint', 0.25, 'fast')],
  });
  const sword = prop('Sword', hero.id, 'handR', transform([0.1, 0.2, 0.3], [10, 20, 30], [0.1, 0.6, 0.1]), {tag: 'anim-held'});
  const p = project('check', travelling(), [camera(0), hero, runner, sword,
    prop('Tip', sword.id, '', transform([0, 1, 0]), {tag: 'anim-held'}),
    prop('Hat', hero.id, 'head', transform([0, 0.3, 0], [0, 45, 0], [0.3, 0.1, 0.3]), {tag: 'anim-held'}),
    prop('Flag', runner.id, 'handL', transform([0, 0.2, 0], [0, 0, 0], [0.1, 0.3, 0.1]), {tag: 'anim-held'})]);
  const text = await run({root: p.run, elf: p.elf}, 'check', /P2E anim done[^\n]*\n/, 120);
  assert.doesNotMatch(text, /P2E (ERROR|CRASH)/);
  const host = execFileSync(dump, [p.pak, '600'], {encoding: 'utf8', maxBuffer: 1 << 24});
  const lines = (from, kind) => [...from.matchAll(new RegExp('P2E anim ' + kind + ' ([0-9a-f =a-z]+?)\\r?\\n', 'g'))]
    .map(m => m[1].trim());
  const names = ['start', 'half', 'end', 'stepping', 'foot', 'lap', 'hit', 'done', 'left', 'fast'];
  const events = lines(host, 'event');
  assert.deepEqual(lines(text, 'event'), events, 'The console sent events in other steps than the host');
  // Every one of them happened: this compares something.
  const hash = name => [...Buffer.from(name)].reduce((h, c) => Math.imul(h ^ c, 16777619) >>> 0, 2166136261)
    .toString(16).padStart(8, '0');
  for (const name of names) assert(events.some(line => line.endsWith(' ' + hash(name))), 'The event ' + name + ' never fired');
  assert.deepEqual(lines(text, 'done'), lines(host, 'done'));
  assert.deepEqual(lines(host, 'done'), ['dropped=0']);

  // Lines of "<step> [<entity>] <floats>": the largest difference of a float.
  const compare = (kind, keys, expected) => {
    const console_ = lines(text, kind).map(line => line.split(' ')), host_ = lines(host, kind).map(line => line.split(' '));
    assert.equal(host_.length, expected, kind);
    assert.equal(console_.length, expected, kind + ': the console did not print every line');
    let largest = 0, span = 0;
    console_.forEach((line, i) => {
      assert.deepEqual(line.slice(0, keys), host_[i].slice(0, keys));
      for (let k = keys; k < line.length; k++) {
        largest = Math.max(largest, Math.abs(float(line[k]) - float(host_[i][k])));
        span = Math.max(span, Math.abs(float(host_[i][k])));
      }
    });
    return {lines: expected, largestDifference: largest, largestValue: span};
  };
  results.agreement = {events: events.length, motion: compare('motion', 1, 600), matrices: compare('matrix', 2, 240)};
  console.log(results.agreement);
  assert(results.agreement.motion.largestDifference < 0.0005, 'Root motion differs from the host');
  assert(results.agreement.matrices.largestDifference < 0.001, 'Attached entities differ from the host');
  assert(results.agreement.motion.largestValue > 0.01, 'The runner did not move');
}

// Cost: six characters of 1008 vertices (below the cooker's advice, so that the
// frames measured are not already late), plain and with 8 events and root motion
// each and 16 attached entities. The plain scene has the same 16 entities as
// ordinary children. EE cycles run at 294.912 MHz.
const us = cycles => Math.round(cycles / 294.912);
results.cost = {};
for (const full of [false, true]) {
  const name = full ? 'full' : 'plain';
  entityNumber = 0;
  const entities = [camera(1)];
  for (let i = 0; i < 6; i++) {
    const at = transform([(i % 3 - 1) * 1.4, 0, -Math.floor(i / 3) * 1.4]);
    const hero = skinned('Character ' + (i + 1), 'anim-hero', at, {
      clip: 'walk', ...(full && {rootMotion: true,
        events: Array.from({length: 8}, (_, k) => event('walk', k / 8, 'e' + k))}),
    }, {quiet: 1});
    entities.push(hero);
    // Three for each of the first four, two for the others.
    for (const joint of i < 4 ? ['handR', 'handL', 'head'] : ['handR', 'head'])
      entities.push(prop('Held ' + entities.length, hero.id, full ? joint : '',
        transform([0, 0.1, 0], [0, 0, 0], [0.1, 0.3, 0.1])));
  }
  const p = project('cost-' + name, {document: character(1008)}, entities);
  const text = await run({root: p.run, elf: p.elf}, 'cost-' + name,
    /P2E anim bench update[\s\S]*P2E perf v=1 [^\n]*\n/, 120);
  assert.doesNotMatch(text, /P2E (ERROR|CRASH)/);
  const numbers = line => Object.fromEntries([...line.matchAll(/(\w+)=(\d+)/g)].map(m => [m[1], Number(m[2])]));
  const bench = numbers(/P2E anim bench update[^(]*/.exec(text)[0]);
  const perf = numbers(text.slice(text.indexOf('P2E anim bench update')).match(/P2E perf v=1 .*/)[0]);
  const delivered = Number(/P2E anim bench-events (\d+)/.exec(text)[1]);
  if (full) assert(delivered >= 6 * 8 * 4, 'The events did not fire while measured: ' + delivered);
  else assert.equal(delivered, 0);
  assert.equal(bench.joint_calls > 0, full, name + ': joint poses ' + bench.joint_calls);
  results.cost[name] = {
    stepUs: us(bench.update), advanceUs: us(bench.advance), jointCallsPerStep: bench.joint_calls,
    jointUsPerStep: us(bench.joint), eventsIn300Steps: delivered, workAvgUs: perf.work_avg_us,
    workP99Us: perf.work_p99_us, updateUs: perf.update_us, submitUs: perf.submit_us, lateOf60: perf.late,
  };
  console.log(name, results.cost[name]);
}
writeFileSync(join(root, 'results.json'), JSON.stringify(results, null, 2));
console.log('PASS console events, attached entities and root motion match the host; figures in', join(root, 'results.json'));
