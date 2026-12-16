// Scripted combat (M-032) in this worktree's private PCSX2 instance: the scene,
// input and expected result of the host test (tests/unit/core/combat), then the
// EE cycles p2e_hitscan takes with 32 targets and a populated collision grid.
// The instance must be set up and stopped. Run from the repository root.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {stageRuntime} from './stage.mjs';

const cook = process.argv[2];
assert(cook, 'Usage: node tests/emulator/combat.mjs <p2cook>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');

const fixture = 'tests/unit/core/combat';
const expected = readFileSync(join(fixture, 'expected.txt'), 'utf8').trim();
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/combat-'));
console.log(root);

const stage = join(root, 'stage');
stageRuntime(stage, fixture);
copyFileSync('tests/emulator/combat.c', join(stage, 'ps2/ee/combat_test.c'));
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('ldflags: ['), 'Update the linker flags for the current template');
writeFileSync(join(stage, 'ps2.yaml'), yaml.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update", '));
const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
writeFileSync(join(root, 'build.log'), built);
assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');

// The benchmark level: 224 static pillars on a 40 m floor and 32 targets
// between them, around a player in the middle.
function benchProject(folder) {
  const cube = '0000000000000001', checker = '0000000000000002';
  const entities = [];
  const add = (name, position, scale, components, tag) => entities.push({
    id: 'c0320001' + String(entities.length + 1).padStart(8, '0'), name, ...(tag && {tag}),
    components: {transform3d: {position, rotation: [0, 0, 0], scale}, ...components},
  });
  const solid = {meshRenderer: {mesh: cube, texture: checker, color: [255, 255, 255, 255]}, collider: {shape: 'mesh'}};
  add('Player', [0, 1.5, 0], [1, 1, 1], {camera: {fovY: 65, near: 0.1, far: 60}, fpsPlayer: {}});
  add('Floor', [0, -0.1, 0], [40, 0.2, 40], solid);
  for (let x = 0; x < 16; x++)
    for (let z = 0; z < 14; z++) add('Pillar', [x * 2.5 - 18.75, 1, z * 2.8 - 18.2], [0.6, 2, 0.6], solid);
  const box = {trigger: {kind: 'script', halfSize: [0.4, 0.8], halfDepth: 0.4}};
  for (let i = 0; i < 32; i++) {
    const angle = i * Math.PI / 16, far = 4 + (i % 4) * 3;
    add('Target', [+(far * Math.sin(angle)).toFixed(3), 1.2, +(far * Math.cos(angle)).toFixed(3)], [1, 1, 1], box,
      'bench-target');
  }
  mkdirSync(join(folder, 'scenes'), {recursive: true});
  copyFileSync(join(fixture, 'project.p2proj'), join(folder, 'project.p2proj'));
  writeFileSync(join(folder, 'scenes/main.p2scene'),
    JSON.stringify({format: 'p2scene', version: 1, name: 'Bench', entities}, null, 2));
}

const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
async function run(name, project, until) {
  const dir = join(root, name);
  mkdirSync(dir);
  execFileSync(cook, ['cook', join(project, 'project.p2proj'), join(dir, 'GAME.PAK')], {stdio: ['ignore', 'ignore', 2]});
  copyFileSync(join(stage, 'build/bin/game.elf'), join(dir, 'game.elf'));
  rmSync(log, {force: true});
  let text = '';
  instance('launch', '--elf', join(dir, 'game.elf'));
  try {
    const deadline = Date.now() + 90000;
    while (Date.now() < deadline && !until.test(text) && !/P2E ERROR/.test(text)) {
      await delay(500);
      if (existsSync(log)) text = readFileSync(log, 'utf8');
    }
  } finally {
    instance('stop');
    writeFileSync(join(dir, 'run.log'), text);
  }
  assert.doesNotMatch(text, /P2E (ERROR|scripts unresolved)/);
  assert.match(text, until, `${name}: the run did not finish`);
  return text;
}

const range = await run('range', fixture, /P2E combat done dropped=\d+/);
const result = range.match(/P2E combat result (.*?)\s*$/m);
assert(result, 'No result line');
console.log(result[1]);
assert.match(range, /P2E combat done dropped=0/);
assert.equal(result[1], expected, 'The PS2 outcome differs from the host test');

const benchDir = join(root, 'bench-project');
benchProject(benchDir);
const bench = await run('bench', benchDir, /P2E bench done/);
for (const line of bench.match(/P2E bench .*?(?=\r?$)/gm)) console.log(line);
assert.match(bench, /P2E bench targets=32 /);
assert.match(bench, /set=around rays=256 target=[1-9]\d* geometry=[1-9]\d* miss=\d+ invalid=0 /);
assert.match(bench, /set=diagonal rays=256 target=0 geometry=0 miss=256 invalid=0 /);
console.log('PASS scripted combat: same outcome as the host test; hitscan timed (PCSX2 cycles, not hardware)');
