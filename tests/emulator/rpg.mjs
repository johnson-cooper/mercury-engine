// The rpg template on the PS2 build: the host test's replay, both rule sets, with
// a memory card save and load, frame cost, and pictures of the emulator window.
// Run from the repository root with this worktree's private instance set up.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {basename, join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {setIni, superblock} from './card.mjs';
import {stageRuntime} from './stage.mjs';

const cook = process.argv[2];
assert(cook, 'Usage: node tests/emulator/rpg.mjs <p2cook>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
const status = () => JSON.parse(instance('status'));
assert.equal(status().running, false, 'Stop this worktree’s private instance first');
mkdirSync('build', {recursive: true});
const root = resolve(mkdtempSync('build/rpg-emu-'));
console.log(root);
const project = join(root, 'project');
const stage = join(root, 'stage');
execFileSync(cook, ['new', project, 'The Quiet Bell', 'rpg'], {stdio: 'inherit'});
stageRuntime(stage, project);
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('ldflags: [') && yaml.includes('debug: true'));
writeFileSync(join(stage, 'ps2.yaml'), yaml
  .replace('debug: true', 'debug: true\n    defines: [P2E_PROFILE=1]')
  .replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update,--wrap=profile_frame", '));
copyFileSync('tests/emulator/rpg.c', join(stage, 'ps2/ee/rpg_test.c'));
copyFileSync('tests/unit/rpg/replay.h', join(stage, 'ps2/ee/replay.h'));
const build = spawnSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
const buildOutput = (build.stdout ?? '') + (build.stderr ?? '');
writeFileSync(join(root, 'build.log'), buildOutput);
if (build.error) throw build.error;
assert.equal(build.status, 0, `PS2Build failed: ${join(root, 'build.log')}`);
assert.doesNotMatch(buildOutput, /\bwarning:/i);

const bin = join(stage, 'build/bin');
const pak = join(bin, 'GAME.PAK');
execFileSync(cook, ['cook', join(project, 'project.p2proj'), pak], {stdio: 'inherit'});
const gameId = readFileSync(pak).readUInt32LE(24).toString(16).toUpperCase().padStart(8, '0');
const elf = join(bin, gameId + '.elf');
copyFileSync(join(bin, 'game.elf'), elf);
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini');
const initial = readFileSync(ini, 'utf8');
assert.match(initial, /^ExtraMemory\s*=\s*false\s*$/mi);
mkdirSync(join(EMU_DIR, 'pcsx2/memcards'), {recursive: true});
const card = mkdtempSync(join(EMU_DIR, 'pcsx2/memcards/rpg-'));
writeFileSync(join(card, '_pcsx2_superblock'), superblock());
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
let output = '';
const taken = new Set();
try {
  let config = setIni(initial, 'Folders', 'MemoryCards', 'memcards');
  config = setIni(config, 'MemoryCards', 'Slot1_Filename', basename(card));
  config = setIni(config, 'MemoryCards', 'Slot1_Enable', 'true');
  config = setIni(config, 'MemoryCards', 'Slot2_Enable', 'false');
  writeFileSync(ini, config);
  rmSync(log, {force: true});
  instance('launch', '--elf', elf);
  const pid = status().running[0];
  const deadline = Date.now() + 360000;
  while (Date.now() < deadline && !/P2E rpg done|P2E ERROR/.test(output)) {
    await delay(150);
    if (existsSync(log)) output = readFileSync(log, 'utf8');
    for (const [, name] of output.matchAll(/P2E rpg shot (\w+)/g)) {
      if (taken.has(name)) continue;
      taken.add(name);
      const shot = spawnSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
        'tests/emulator/capture.ps1', '-ProcessId', String(pid), '-Out', join(root, `ps2-${name}.png`)],
        {encoding: 'utf8'});
      if (shot.status !== 0) console.log(`No picture of ${name}: ${shot.stderr}`);
    }
  }
} finally {
  instance('stop');
  writeFileSync(ini, initial);
  writeFileSync(join(root, 'run.log'), output);
}
for (const line of output.match(/P2E (?:rpg|save|load) .+/g) ?? []) console.log(line);
assert.doesNotMatch(output, /P2E (ERROR|scripts unresolved)/);
assert.match(output, /P2E save slot=0 status=1/);
assert.match(output, /P2E load slot=0 status=1/);
assert.match(output, /P2E rpg done pass=1/);
assert.match(output, /P2E rpg cost combat frames=[1-9]\d*/);
assert.match(output, /P2E rpg cost menu frames=[1-9]\d*/);
const expected = readFileSync('tests/unit/rpg/expected.txt', 'utf8').trim().split(/\r?\n/);
assert.deepEqual([...output.matchAll(/P2E rpg result (.+)/g)].map(m => m[1].trim()), expected);
