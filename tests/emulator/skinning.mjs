// Skeletal animation on the console (M-037, contract C15): skinned positions
// against the host, the picture against the editor's Play view, and what
// skinning costs at about 1000, 4000 and 12288 vertices with 32 joints blending.
//   node tests/emulator/skinning.mjs <p2cook> <p2e_editor> <p2e_skin_dump>
// Uses this worktree's private instance, which must be set up and stopped.
// Times are PCSX2's, not a console's.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {copyFileSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {character} from '../fixtures/skin/generate.mjs';
import {run} from './diagnostics.mjs';
import {capture, decodePng, emulatorArea} from './picture.mjs';
import {stageRuntime} from './stage.mjs';

const [cook, editor, dump] = process.argv.slice(2);
assert(cook && editor && dump, 'Usage: node tests/emulator/skinning.mjs <p2cook> <p2e_editor> <p2e_skin_dump>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
mkdirSync('runtime/ps2/build', {recursive: true});
mkdirSync(join(EMU_DIR, 'pcsx2/memcards'), {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/skinning-'));
console.log(root);

const stage = join(root, 'stage');
stageRuntime(stage);
copyFileSync('tests/emulator/skinning.c', join(stage, 'ps2/ee/skinning_test.c'));
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('debug: true') && yaml.includes('ldflags: ['), 'Update the flags for the current template');
const wraps = ['p2e_world_update', 'p2e_skin_palette', 'p2e_skin_vertices'].map(w => `"-Wl,--wrap=${w}", `).join('');
writeFileSync(join(stage, 'ps2.yaml'), yaml
  .replace('debug: true', 'debug: true\n    defines: [P2E_PROFILE=1]')
  .replace('ldflags: [', 'ldflags: [' + wraps));
const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
writeFileSync(join(root, 'build.log'), built);
assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');
const elf = join(stage, 'build/bin/game.elf');
// The reference draw path without VU1, for the picture.
const plain = join(root, 'stage-ee');
stageRuntime(plain);
writeFileSync(join(plain, 'ps2.yaml'), yaml.replace('debug: true', 'debug: true\n    defines: [P2E_EE_ONLY]'));
assert.doesNotMatch(execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: plain, encoding: 'utf8'}), /\bwarning:/i,
  'The EE-only build has warnings');

// A camera on the generated character, or on a grid of them.
function project(name, {vertices = 1008, copies = 1, tag, clip = 'walk', speed = 1, animated = true}) {
  const folder = join(root, name);
  execFileSync(cook, ['new', folder, 'Skinning']);
  const manifest = JSON.parse(readFileSync(join(folder, 'project.p2proj')));
  const file = join(folder, manifest.startupScene);
  const id = 'c0370000000000a1';
  mkdirSync(join(folder, 'assets'), {recursive: true});
  writeFileSync(join(folder, 'assets/character.gltf'), JSON.stringify(character(vertices)));
  writeFileSync(join(folder, 'assets/character.gltf.meta'), JSON.stringify({id}));
  const columns = Math.ceil(Math.sqrt(copies));
  const entities = [{
    id: 'c037000000000001', name: 'Camera',
    components: {
      transform3d: {position: [0, 1.0, 2.6 * Math.max(1, columns * 0.6)], rotation: [0, 0, 0], scale: [1, 1, 1]},
      camera: {fovY: 60, near: 0.1, far: 50},
    },
  }];
  for (let i = 0; i < copies; i++) {
    const x = copies > 1 ? (i % columns - (columns - 1) / 2) * 1.2 : 0;
    const z = copies > 1 ? -Math.floor(i / columns) * 1.2 : 0;
    entities.push({
      id: 'c0370001' + String(i + 1).padStart(8, '0'), name: 'Character ' + (i + 1), ...(tag && {tag}),
      components: {
        transform3d: {position: [x, 0, z], rotation: [0, 0, 0], scale: [1, 1, 1]},
        meshRenderer: {mesh: id, texture: '0000000000000000', color: [255, 255, 255, 255], lighting: 'lit'},
        ...(animated && {skin: {clip, autoplay: true, loop: true, speed}}),
      },
    });
  }
  // A strong sun from one side, so that the shading follows the skinned normals.
  const environment = {ambient: [90, 90, 90, 255], sunColor: [220, 220, 220, 255], sunDirection: [1, 0.4, 0.5]};
  writeFileSync(file, JSON.stringify({format: 'p2scene', version: 1, name: 'Skinning', environment, entities}));
  const run = join(folder, 'run');
  mkdirSync(run);
  const cooked = spawnSync(cook, ['cook', join(folder, 'project.p2proj'), join(run, 'GAME.PAK')],
    {stdio: ['ignore', 'ignore', 'pipe'], encoding: 'utf8'});
  // The large cost scenes are meant to be past the cooker's advice. The suite
  // fails a step that prints a warning, so that one is asserted here instead.
  const lines = cooked.stderr.split(/\r?\n/).filter(Boolean);
  const advice = lines.filter(line => line.includes('skinned vertices; above'));
  assert.equal(advice.length, animated && copies * vertices > 6144 ? 1 : 0, cooked.stderr);
  for (const line of lines) if (!advice.includes(line)) console.error(line);
  assert.equal(cooked.status, 0, cooked.stderr);
  copyFileSync(elf, join(run, 'game.elf'));
  return {folder, run, pak: join(run, 'GAME.PAK'), elf: join(run, 'game.elf')};
}

const float = hex => Buffer.from(hex, 'hex').readFloatBE(0);
const results = {};

// Positions: the console's state and vertices against the host's from the same state.
{
  const p = project('positions', {tag: 'skin-dump'});
  const text = await run({root: p.run, elf: p.elf}, 'positions', /P2E skin done/, 90);
  assert.doesNotMatch(text, /P2E (ERROR|CRASH)/);
  const state = /P2E skin state (\d+) (\w{8}) (\d+) (\w{8}) (\w{8}) (\w{8}) (\w{8}) (\d+)/.exec(text).slice(1);
  const console_ = [...text.matchAll(/P2E skin v (\d+) ((?:\w{8} ?){6})/g)]
    .map(m => [Number(m[1]), ...m[2].trim().split(' ').map(float)]);
  const host = execFileSync(dump, [p.pak, ...state], {encoding: 'utf8', maxBuffer: 1 << 24})
    .trim().split(/\r?\n/).map(line => line.split(' ').map(Number));
  assert.equal(host.length, 1008);
  assert.equal(console_.length, host.length, 'The console did not print every vertex');
  let position = 0, normal = 0, moved = 0;
  console_.forEach(([index, ...values], i) => {
    assert.equal(index, i);
    for (let k = 0; k < 3; k++) {
      position = Math.max(position, Math.abs(values[k] - host[i][3 + k]));
      normal = Math.max(normal, Math.abs(values[3 + k] - host[i][6 + k]));
      moved = Math.max(moved, Math.abs(values[k] - host[i][k]));
    }
  });
  results.positions = {state: state.join(' '), blendLeftSeconds: float(state[4]), vertices: host.length,
    largestPositionDifference: position, largestNormalDifference: normal, farthestFromBindPose: moved};
  console.log(results.positions);
  assert(float(state[4]) > 0, 'The dumped state is not in a blend');
  assert(position < 0.0005 && normal < 0.002, 'Console and host skinning differ');
  assert(moved > 0.1, 'The dumped pose is the bind pose');
}

// The picture: the console against the editor's Play view, on a clip held at its
// start. The editor's stopped view, in the bind pose, must not match as well.
{
  const p = project('picture', {speed: 0});
  const W = 320, H = 224;
  const resample = (image, [left, top, width, height]) => {
    const out = [];
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
      const sum = [0, 0, 0];
      let n = 0;
      for (let v = Math.floor(y * height / H); v < Math.floor((y + 1) * height / H); v++)
        for (let u = Math.floor(x * width / W); u < Math.floor((x + 1) * width / W); u++) {
          const q = image.pixel(left + u, top + v);
          for (let k = 0; k < 3; k++) sum[k] += q[k];
          n++;
        }
      out.push(sum.map(s => s / Math.max(n, 1)));
    }
    return out;
  };
  // Pixels that are not the background colour of the corner.
  const shape = image => image.map(q => q.some((v, k) => Math.abs(v - image[0][k]) > 30));
  const overlap = (a, b) => {
    let both = 0, either = 0;
    a.forEach((v, i) => { both += v && b[i]; either += v || b[i]; });
    return both / Math.max(either, 1);
  };
  const shot = (name, ...extra) => {
    const png = join(p.folder, name + '.png');
    const printed = execFileSync(editor, [join(p.folder, 'project.p2proj'), '--screenshot', png, '--game', ...extra],
      {stdio: ['ignore', 'pipe', 2], encoding: 'utf8'});
    const area = /^viewport (\d+) (\d+) (\d+) (\d+)/m.exec(printed)?.slice(1).map(Number);
    assert(area && area[2] >= W, 'The editor did not report a usable viewport');
    return resample(decodePng(png), area);
  };
  const playing = shot('editor-play', '--play', '--frames', '40');
  const bind = shot('editor-bind');
  const console_ = async name => {
    await capture(p.run, join(p.folder, name + '.png'));
    const captured = decodePng(join(p.folder, name + '.png'));
    return resample(captured, emulatorArea(captured));
  };
  const difference = (a, b) => a.reduce((sum, q, i) => sum + q.reduce((s, v, k) => s + Math.abs(v - b[i][k]), 0), 0) / (W * H * 3);
  const seen = await console_('console');
  copyFileSync(join(plain, 'build/bin/game.elf'), p.elf);
  const seenWithoutVu = await console_('console-ee');
  const mean = difference(seen, playing);
  results.picture = {meanDifference: mean, vuAgainstEe: difference(seen, seenWithoutVu), silhouetteOverlap: overlap(shape(playing), shape(seen)),
    overlapWithBindPose: overlap(shape(bind), shape(seen)), shapePixels: shape(seen).filter(Boolean).length,
    console: join(p.folder, 'console.png'), editor: join(p.folder, 'editor-play.png')};
  console.log(results.picture);
  assert(results.picture.shapePixels > 1500, 'The character is hardly visible');
  assert(mean < 6 && results.picture.silhouetteOverlap > 0.9, 'The console differs from the editor');
  assert(results.picture.overlapWithBindPose < 0.75, 'The picture would pass in the bind pose');
  assert(results.picture.vuAgainstEe < 0.1, 'The VU1 and EE pictures differ');
}

// Cost. EE cycles run at 294.912 MHz; a 60 Hz frame is 16683 us.
const us = cycles => Math.round(cycles / 294.912);
results.cost = {};
const cases = {
  '1008': {vertices: 1008},
  '4032': {vertices: 4032},
  '12288': {vertices: 12288},
  '12x1008': {vertices: 1008, copies: 12},
  '12288-not-skinned': {vertices: 12288, animated: false},
};
for (const [name, options] of Object.entries(cases)) {
  const p = project('cost-' + name, {tag: 'skin-bench', ...options});
  const text = await run({root: p.run, elf: p.elf}, 'cost-' + name, /P2E skin bench[^\n]*\n[\s\S]*P2E perf v=1 [^\n]*\n/, 120);
  assert.doesNotMatch(text, /P2E (ERROR|CRASH)/);
  const bench = Object.fromEntries([.../P2E skin bench ([^(]*)/.exec(text)[1].matchAll(/(\w+)=(\d+)/g)]
    .map(m => [m[1], Number(m[2])]));
  const perf = Object.fromEntries([...text.slice(text.indexOf('P2E skin bench')).match(/P2E perf v=1 .*/)[0]
    .matchAll(/(\w+)=(\d+)/g)].map(m => [m[1], Number(m[2])]));
  const copies = options.copies ?? 1, animated = options.animated !== false;
  if (animated) {
    assert.equal(bench.vertices, options.vertices);
    assert(bench.calls > 0 && bench.blending === bench.calls, name + ': not every measured call was blending');
  } else assert.equal(bench.calls, 0);
  results.cost[name] = {
    instances: copies, verticesTogether: options.vertices * copies,
    paletteUsPerInstance: us(bench.palette_avg), verticesUsPerInstance: us(bench.vertex_avg),
    skinningUsPerFrame: us((bench.palette_avg + bench.vertex_avg) * copies),
    cyclesPerVertex: animated ? Math.round(bench.vertex_avg / bench.vertices) : 0,
    workAvgUs: perf.work_avg_us, workP99Us: perf.work_p99_us, updateUs: perf.update_us, submitUs: perf.submit_us,
    gsWaitUs: perf.gs_wait_us, frameAvgUs: perf.frame_avg_us, lateOf60: perf.late, triangles: perf.tris,
  };
  console.log(name, results.cost[name]);
}
writeFileSync(join(root, 'results.json'), JSON.stringify(results, null, 2));
console.log('PASS console skinning matches the host and the editor; figures in', join(root, 'results.json'));
