import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {basename, join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {setIni, superblock} from './card.mjs';
import {stageRuntime} from './stage.mjs';

const cook = process.argv[2];
assert(cook, 'Usage: node tests/emulator/dialogue.mjs <p2cook>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop this worktree’s private instance first');
mkdirSync('build', {recursive: true});
const root = resolve(mkdtempSync('build/dialogue-emu-'));
console.log(root);
const fixture = 'tests/fixtures/dialogue';
const project = join(fixture, 'project');
stageRuntime(root, project);
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('debug: true') && yaml.includes('ldflags: ['));
writeFileSync(join(root, 'ps2.yaml'), yaml
  .replace('debug: true', 'debug: true\n    defines: [P2E_PROFILE=1]')
  .replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update,--wrap=profile_frame", '));
copyFileSync('tests/emulator/dialogue.c', join(root, 'ps2/ee/dialogue_test.c'));
copyFileSync(join(fixture, 'replay.h'), join(root, 'ps2/ee/replay.h'));
const build = spawnSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: root, encoding: 'utf8'});
const buildOutput = (build.stdout ?? '') + (build.stderr ?? '');
writeFileSync(join(root, 'build.log'), buildOutput);
if (build.error) throw build.error;
assert.equal(build.status, 0, buildOutput);
assert.doesNotMatch(buildOutput, /\bwarning:/i);

const bin = join(root, 'build/bin');
const pak = join(bin, 'GAME.PAK');
execFileSync(cook, ['cook', join(project, 'project.p2proj'), pak], {stdio: 'inherit'});
const gameId = readFileSync(pak).readUInt32LE(24).toString(16).toUpperCase().padStart(8, '0');
const elf = join(bin, gameId + '.elf');
copyFileSync(join(bin, 'game.elf'), elf);
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini');
const initial = readFileSync(ini, 'utf8');
assert.match(initial, /^ExtraMemory\s*=\s*false\s*$/mi);
mkdirSync(join(EMU_DIR, 'pcsx2/memcards'), {recursive: true});
const card = mkdtempSync(join(EMU_DIR, 'pcsx2/memcards/dialogue-'));
writeFileSync(join(card, '_pcsx2_superblock'), superblock());
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
let output = '';
try {
  let config = setIni(initial, 'Folders', 'MemoryCards', 'memcards');
  config = setIni(config, 'MemoryCards', 'Slot1_Filename', basename(card));
  config = setIni(config, 'MemoryCards', 'Slot1_Enable', 'true');
  config = setIni(config, 'MemoryCards', 'Slot2_Enable', 'false');
  writeFileSync(ini, config);
  rmSync(log, {force: true});
  instance('launch', '--elf', elf);
  const deadline = Date.now() + 60000;
  while (Date.now() < deadline && !/P2E dialogue done|P2E ERROR/.test(output)) {
    await delay(250);
    if (existsSync(log)) output = readFileSync(log, 'utf8');
  }
} finally {
  instance('stop');
  writeFileSync(ini, initial);
  writeFileSync(join(root, 'run.log'), output);
}
for (const line of output.match(/P2E (?:dialogue|save|load) .+/g) ?? []) console.log(line);
assert.doesNotMatch(output, /P2E (ERROR|scripts unresolved)/);
assert.match(output, /P2E save slot=0 status=1/);
assert.match(output, /P2E load slot=0 status=1/);
assert.match(output, /P2E dialogue done pass=1/);
assert.match(output, /P2E dialogue open frames=[1-9]\d*/);
const expected = readFileSync(join(fixture, 'expected.txt'), 'utf8').trim();
assert.equal(output.match(/P2E dialogue result (.+)/)?.[1].trim(), expected);
