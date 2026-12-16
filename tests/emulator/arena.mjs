// Run from the repository root with this worktree's private instance set up.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {stageRuntime} from './stage.mjs';

const cook = process.argv[2];
assert(cook, 'Usage: node tests/emulator/arena.mjs <p2cook>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
mkdirSync('build', {recursive: true});
const root = resolve(mkdtempSync('build/arena-emu-'));
console.log(root);
const project = join(root, 'project');
const stage = join(root, 'stage');
execFileSync(cook, ['new', project, 'Foundry Circuit', 'arena'], {stdio: 'inherit'});
stageRuntime(stage, project);
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('ldflags: [') && yaml.includes('debug: true'));
writeFileSync(join(stage, 'ps2.yaml'), yaml
  .replace('debug: true', 'debug: true\n    defines: [P2E_PROFILE=1]')
  .replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update,--wrap=profile_frame", '));
copyFileSync('tests/emulator/arena.c', join(stage, 'ps2/ee/arena_test.c'));
copyFileSync('tests/unit/arena/replay.h', join(stage, 'ps2/ee/replay.h'));
const elf = join(stage, 'build/bin/game.elf');
const build = spawnSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
const logFile = join(root, 'build.log');
const output = (build.stdout ?? '') + (build.stderr ?? '');
writeFileSync(logFile, output);
if (build.error) throw build.error;
assert.equal(build.status, 0, `PS2Build failed: ${logFile}`);
assert.doesNotMatch(output, /\bwarning:/i);
execFileSync(cook, ['cook', join(project, 'project.p2proj'), join(stage, 'build/bin/GAME.PAK')], {stdio: 'inherit'});
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
rmSync(log, {force: true});
let text = '';
instance('launch', '--elf', elf);
try {
  const deadline = Date.now() + 110000;
  while (Date.now() < deadline && !/P2E arena done|P2E ERROR/.test(text)) {
    await delay(250);
    if (existsSync(log)) text = readFileSync(log, 'utf8');
  }
} finally {
  instance('stop');
  writeFileSync(join(root, 'run.log'), text);
}
for (const line of text.match(/P2E arena .+/g) ?? []) console.log(line);
assert.doesNotMatch(text, /P2E (ERROR|scripts unresolved)/);
assert.match(text, /P2E arena done pass=1/);
assert.match(text, /P2E arena active frames=[1-9]\d*/);
const expected = readFileSync('tests/unit/arena/expected.txt', 'utf8').trim();
assert.equal(text.match(/P2E arena result (.+)/)?.[1].trim(), expected);
