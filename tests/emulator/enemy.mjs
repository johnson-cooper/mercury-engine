// The scripted enemy (M-033) in this worktree's private PCSX2 instance: the
// scene, input and expected result of the host test (tests/unit/core/enemy),
// then the EE cycles of path searches over a full 128 by 128 grid.
// The instance must be set up and stopped. Run from the repository root.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {stageRuntime} from './stage.mjs';

const cook = process.argv[2];
assert(cook, 'Usage: node tests/emulator/enemy.mjs <p2cook>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');

const fixture = 'tests/unit/core/enemy';
const expected = readFileSync(join(fixture, 'expected.txt'), 'utf8').trim();
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/enemy-'));
console.log(root);

const stage = join(root, 'stage');
stageRuntime(stage, fixture);
copyFileSync('tests/emulator/enemy.c', join(stage, 'ps2/ee/enemy_test.c'));
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('ldflags: ['), 'Update the linker flags for the current template');
writeFileSync(join(stage, 'ps2.yaml'),
  yaml.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update", "-Wl,--wrap=p2e_nav_update", '));
const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
writeFileSync(join(root, 'build.log'), built);
assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');

// The benchmark level: a 64 unit floor, which cooks to 128 by 128 cells.
function benchProject(folder) {
  const cube = '0000000000000001', checker = '0000000000000002';
  const entity = (n, name, position, scale, components, tag) => ({
    id: 'c0330001' + String(n).padStart(8, '0'), name, ...(tag && {tag}),
    components: {transform3d: {position, rotation: [0, 0, 0], scale}, ...components},
  });
  const entities = [
    entity(1, 'Player', [0, 1.5, 0], [1, 1, 1], {camera: {fovY: 65, near: 0.1, far: 60}, fpsPlayer: {}}),
    entity(2, 'Floor', [0, -0.1, 0], [64, 0.2, 64],
      {meshRenderer: {mesh: cube, texture: checker, color: [255, 255, 255, 255]}, collider: {shape: 'mesh'}}),
    entity(3, 'Agent', [0, 1, 0], [1, 1, 1], {}, 'bench-agent'),
  ];
  mkdirSync(join(folder, 'scenes'), {recursive: true});
  copyFileSync(join(fixture, 'project.p2proj'), join(folder, 'project.p2proj'));
  writeFileSync(join(folder, 'scenes/main.p2scene'),
    JSON.stringify({format: 'p2scene', version: 1, name: 'Bench', navigation: true, entities}, null, 2));
}

const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
async function run(name, project, until) {
  const dir = join(root, name);
  mkdirSync(dir);
  const started = Date.now();
  execFileSync(cook, ['cook', join(project, 'project.p2proj'), join(dir, 'GAME.PAK')], {stdio: ['ignore', 'ignore', 2]});
  console.log(`${name}: cooked in ${Date.now() - started} ms, GAME.PAK ${statSync(join(dir, 'GAME.PAK')).size} bytes`);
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

const yard = await run('yard', fixture, /P2E enemy done dropped=\d+/);
const result = yard.match(/P2E enemy result (.*?)\s*$/m);
assert(result, 'No result line');
console.log(result[1]);
console.log(yard.match(/P2E enemy steps=.*?(?=\r?$)/m)[0]);
assert.match(yard, /P2E enemy done dropped=0/);
assert.equal(result[1], expected, 'The PS2 outcome differs from the host test');

const benchDir = join(root, 'bench-project');
benchProject(benchDir);
const bench = await run('bench', benchDir, /P2E bench done/);
for (const line of bench.match(/P2E bench .*?(?=\r?$)/gm)) console.log(line);
assert.match(bench, /P2E bench grid=128x128 /);
assert.match(bench, /set=straight status=ready waypoints=1 /);
assert.match(bench, /set=island status=none /);
assert.match(bench, /set=pillars-island status=none /);
assert.match(bench, /set=scatter status=ready /);
// More than P2E_NAV_WAYPOINTS turns: the whole search runs, then reports the limit.
assert.match(bench, /set=serpentine status=length-limit /);
console.log('PASS scripted enemy: same outcome as the host test; searches timed (PCSX2 cycles, not hardware)');
