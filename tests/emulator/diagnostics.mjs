// Isolated host: runs for crash, soak and recovery tests.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {basename, join, resolve} from 'node:path';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR, RUN_FILE, readJson} from '../../tools/emulator/lib.mjs';
import {stageRuntime} from './stage.mjs';
import {fixture} from './streams.mjs';
import {setIni, superblock} from './card.mjs';

const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');

export function prepare(name, sources, wraps, defines = []) {
  const cook = process.argv[2];
  assert(cook, 'Supply the path to p2cook');
  assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
  mkdirSync('runtime/ps2/build', {recursive: true});
  const root = resolve(mkdtempSync('runtime/ps2/build/' + name + '-'));
  console.log(root);
  stageRuntime(root);
  for (const file of sources) copyFileSync(join('tests/emulator', file), join(root, 'ps2/ee', file));
  writeFileSync(join(root, 'ps2/ee/build_id.h'), '#define P2E_BUILD_ID "test-' + name + '"\n');
  const template = readFileSync('runtime/ps2/staged.yaml', 'utf8');
  assert(template.includes('ldflags: ['));
  const flags = wraps.map(w => '"-Wl,--wrap=' + w + '", ').join('');
  writeFileSync(join(root, 'ps2.yaml'), template.replace('ldflags: [', 'defines: [' + defines.join(', ') +
    ']\n    ldflags: [' + flags));
  fixture(root, {long: 14, quads: 8, textureSize: 32});
  const pak = join(root, 'GAME.PAK');
  execFileSync(cook, ['cook', join(root, 'project.p2proj'), pak]);
  const gameId = readFileSync(pak).readUInt32LE(24).toString(16).toUpperCase().padStart(8, '0');
  const elf = join(root, gameId + '.elf');
  rebuild({root, elf});
  return {elf, root, pak};
}

export function rebuild({root, elf}) {
  const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: root, encoding: 'utf8'});
  assert.doesNotMatch(built, /\bwarning:/i);
  copyFileSync(join(root, 'build/bin/game.elf'), elf);
}

export async function run({elf, root}, name, finished, seconds, capture = false) {
  const original = readFileSync(ini, 'utf8');
  assert.match(original, /^ExtraMemory\s*=\s*false\s*$/mi);
  const card = mkdtempSync(join(EMU_DIR, 'pcsx2/memcards/p2e-test-'));
  let text = '';
  try {
    writeFileSync(join(card, '_pcsx2_superblock'), superblock());
    let settings = setIni(original, 'Folders', 'MemoryCards', 'memcards');
    settings = setIni(settings, 'MemoryCards', 'Slot1_Filename', basename(card));
    settings = setIni(settings, 'MemoryCards', 'Slot1_Enable', 'true');
    settings = setIni(settings, 'MemoryCards', 'Slot2_Enable', 'false');
    writeFileSync(ini, settings);
    rmSync(log, {force: true});
    instance('launch', '--elf', elf);
    const start = Date.now();
    while (Date.now() - start < seconds * 1000) {
      await delay(500);
      if (!existsSync(log)) continue;
      text = readFileSync(log, 'utf8');
      if (/P2E (ERROR|CRASH)/.test(text) || finished.test(text)) break;
    }
    console.log(name, (Date.now() - start) / 1000, 'wall seconds from launch');
    if (capture) {
      await delay(300);
      execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'tests/emulator/capture.ps1',
        '-ProcessId', String(readJson(RUN_FILE).pid), '-Out', join(root, name + '.png')]);
      text = readFileSync(log, 'utf8');
    }
  } finally {
    instance('stop');
    writeFileSync(ini, original);
    rmSync(card, {recursive: true, force: true});
    writeFileSync(join(root, name + '.log'), text);
  }
  assert(finished.test(text), text.slice(-1200));
  return text;
}
