// Play the scripted sample in this worktree's private PCSX2 instance, with a
// disposable folder memory card. The instance must be set up and stopped. Run
// from the repository root.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {basename, join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {setIni, superblock} from './card.mjs';
import {stageRuntime} from './stage.mjs';

const cook = process.argv[2];
assert(cook, 'Usage: node tests/emulator/gameplay.mjs <p2cook>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const original = readFileSync(ini, 'utf8');
assert.match(original, /^ExtraMemory\s*=\s*false\s*$/mi);

mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/play-'));
console.log(root);
const project = join(root, 'demo'), stage = join(root, 'stage');
execFileSync(cook, ['new', project, 'Lantern Keeper', 'gameplay']);
stageRuntime(stage, project);
// Keep the shared garden route. Drive Continue with a d-pad edge, then CROSS.
const driver = readFileSync('tests/emulator/gameplay.c', 'utf8');
const resume = 'input.buttons = P2E_PAD_SQUARE; // load slot 0';
assert(driver.includes(resume), 'Update the title input for the gameplay driver');
writeFileSync(join(stage, 'ps2/ee/gameplay_test.c'), driver
  .replace(resume, 'input.buttons = P2E_PAD_DOWN;')
  .replace('if (stage == 2 && !title)', `if (stage == 2 && title && step == 62) {
        const uint32_t first = p2e_find(w, p2e_hash("title-item"), P2E_NONE);
        const uint32_t second = p2e_find(w, p2e_hash("title-item"), first);
        if (second != P2E_NONE && p2e_focused(w) == second) {
            printf("P2E demo focused continue\\n");
            input.buttons = P2E_PAD_CROSS;
        }
    }
    if (stage == 2 && !title)`));
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('ldflags: ['), 'Update the linker flags for the current template');
writeFileSync(join(stage, 'ps2.yaml'), yaml.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update", '));
const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
writeFileSync(join(root, 'build.log'), built);
assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');

const bin = join(stage, 'build/bin'), pak = join(bin, 'GAME.PAK');
execFileSync(cook, ['cook', join(project, 'project.p2proj'), pak]);
const id = readFileSync(pak).readUInt32LE(24).toString(16).toUpperCase().padStart(8, '0');
// PCSX2 filters folder cards by the ELF basename.
const elf = join(bin, id + '.elf');
copyFileSync(join(bin, 'game.elf'), elf);

const cards = join(EMU_DIR, 'pcsx2/memcards');
mkdirSync(cards, {recursive: true});
const card = mkdtempSync(join(cards, 'p2e-play-'));
let text = '';
try {
  writeFileSync(join(card, '_pcsx2_superblock'), superblock());
  let config = setIni(original, 'Folders', 'MemoryCards', 'memcards');
  config = setIni(config, 'MemoryCards', 'Slot1_Filename', basename(card));
  config = setIni(config, 'MemoryCards', 'Slot1_Enable', 'true');
  config = setIni(config, 'MemoryCards', 'Slot2_Enable', 'false');
  writeFileSync(ini, config);
  rmSync(log, {force: true});
  instance('launch', '--elf', elf);
  try {
    const deadline = Date.now() + 90000;
    while (Date.now() < deadline && !/P2E demo finished|P2E ERROR/.test(text)) {
      await delay(500);
      if (existsSync(log)) text = readFileSync(log, 'utf8');
    }
  } finally {
    instance('stop');
    writeFileSync(join(root, 'run.log'), text);
  }
} finally {
  writeFileSync(ini, original);
  rmSync(card, {recursive: true, force: true});
}
for (const line of text.match(/P2E (?:demo|save|load|ERROR|scripts).*/g) ?? []) console.log(line);
assert.doesNotMatch(text, /P2E (ERROR|scripts unresolved|demo missing|card service unavailable)/);
assert.match(text, /P2E demo gate rose=([1-9]\d*) flies=[1-9]/, 'The gate did not rise or no firefly was out');
assert.match(text, /P2E save slot=0 status=1/);
assert.match(text, /P2E demo won=1 lit=3/);
assert.match(text, /P2E demo focused continue/);
assert.match(text, /P2E load slot=0 status=1/);
assert.match(text, /P2E demo resumed lit=2 won=0/);
console.log('PASS scripted sample: lanterns, pool, gate, exit, save and resume');
