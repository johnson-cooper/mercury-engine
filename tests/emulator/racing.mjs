// The racing template on the PS2 build: the host test's replay from the start
// menu to the results, frame cost, the best lap on a memory card across a
// restart, and pictures of the emulator window. Run from the repository root
// with this worktree's private instance set up.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {basename, join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {setIni, superblock} from './card.mjs';
import {stageRuntime} from './stage.mjs';

const cook = process.argv[2];
assert(cook, 'Usage: node tests/emulator/racing.mjs <p2cook>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
const status = () => JSON.parse(instance('status'));
assert.equal(status().running, false, 'Stop this worktree’s private instance first');
mkdirSync('build', {recursive: true});
const root = resolve(mkdtempSync('build/racing-emu-'));
console.log(root);
const project = join(root, 'project');
const stage = join(root, 'stage');
execFileSync(cook, ['new', project, 'Sunspur Circuit', 'racing'], {stdio: 'inherit'});
stageRuntime(stage, project);
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('ldflags: [') && yaml.includes('debug: true'));
writeFileSync(join(stage, 'ps2.yaml'), yaml
  .replace('debug: true', 'debug: true\n    defines: [P2E_PROFILE=1]')
  .replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update,--wrap=profile_frame", '));
copyFileSync('tests/emulator/racing.c', join(stage, 'ps2/ee/racing_test.c'));
copyFileSync('tests/unit/racing/replay.h', join(stage, 'ps2/ee/replay.h'));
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
const card = mkdtempSync(join(EMU_DIR, 'pcsx2/memcards/racing-'));
writeFileSync(join(card, '_pcsx2_superblock'), superblock());
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');

/** One start of the console, until the driver says it is done. */
async function play(name) {
  let output = '';
  const taken = new Set();
  rmSync(log, {force: true});
  instance('launch', '--elf', elf);
  try {
    const pid = status().running[0];
    const deadline = Date.now() + 360000;
    while (Date.now() < deadline && !/P2E racing done|P2E ERROR/.test(output)) {
      await delay(150);
      if (existsSync(log)) output = readFileSync(log, 'utf8');
      for (const [, shot] of output.matchAll(/P2E racing shot (\w+)/g)) {
        // The first start's menu goes by before a picture of it can be taken.
        if (taken.has(shot) || (name === 'first' && shot === 'menu')) continue;
        taken.add(shot);
        const run = spawnSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
          'tests/emulator/capture.ps1', '-ProcessId', String(pid), '-Out', join(root, `ps2-${shot}.png`)],
          {encoding: 'utf8'});
        if (run.status !== 0) console.log(`No picture of ${shot}: ${run.stderr}`);
      }
    }
  } finally {
    instance('stop');
    writeFileSync(join(root, `run-${name}.log`), output);
  }
  for (const line of output.match(/P2E (?:racing|save|load|ready|mem) .+/g) ?? []) console.log(line.trim());
  assert.doesNotMatch(output, /P2E (ERROR|WARNING|scripts unresolved)/);
  return output;
}

let first, second;
try {
  let config = setIni(initial, 'Folders', 'MemoryCards', 'memcards');
  config = setIni(config, 'MemoryCards', 'Slot1_Filename', basename(card));
  config = setIni(config, 'MemoryCards', 'Slot1_Enable', 'true');
  config = setIni(config, 'MemoryCards', 'Slot2_Enable', 'false');
  writeFileSync(ini, config);
  first = await play('first');
  second = await play('second');
} finally {
  writeFileSync(ini, initial);
}

// The same order and laps as on the desktop. The two processors round
// differently, so the times are only close.
const expected = readFileSync('tests/unit/racing/expected.txt', 'utf8').trim().split(/\r?\n/);
const results = [...first.matchAll(/P2E racing result (.+)/g)].map(m => m[1].trim());
assert.equal(results.length, expected.length, 'The console race did not finish');
assert.equal(results[0], expected[0]);
const fields = line => Object.fromEntries(line.split(' ').map(f => f.split('=')).map(([k, v]) => [k, Number(v)]));
for (let i = 1; i < expected.length; i++) {
  const desktop = fields(expected[i]);
  const console_ = fields(results[i]);
  const differences = Object.keys(desktop).filter(k => k !== 'car').map(k => {
    assert(Math.abs(console_[k] - desktop[k]) <= desktop[k] * 0.02,
      `car ${desktop.car} ${k}: ${console_[k]} steps on the console, ${desktop[k]} on the desktop`);
    return `${k}=${console_[k] - desktop[k]}`;
  });
  console.log(`Car ${desktop.car}, console minus desktop, steps: ${differences.join(' ')}`);
}
assert.match(first, /P2E racing done pass=1 place=1 /);
assert.match(first, /P2E save slot=0 status=1/);
for (const name of ['all', 'race', 'results'])
  assert.match(first, new RegExp(`P2E racing cost ${name} frames=[1-9]\\d* late=0 `));
const player = fields(results[1]);
const best = Math.min(player.lap1, player.lap2, player.lap3);
assert.match(second, /P2E load slot=0 status=1/);
assert.equal(Number(/P2E racing best (\d+)/.exec(second)?.[1]), best, 'The best lap after a restart');
console.log(`Racing passed. Pictures in ${root}`);
