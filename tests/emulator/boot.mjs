// Boot the platformer as if it had been started from a USB stick or a memory card,
// using PCSX2's emulated mass storage device and folder memory card.
//   node tests/emulator/boot.mjs <cooked platformer directory> <p2cook>
// Needs ps2build on PATH and this worktree's instance set up and stopped.
//
// PCSX2 can only start an ELF from host:, so each test ELF wraps main() to pass
// the argv[0] a launcher would pass. Everything after that (IOP reset, drivers,
// device wait, GAME.PAK) is the shipping code. The private INI is restored.
import {setIni, superblock} from './card.mjs';
import {fatImage} from './fat.mjs';
import {stageRuntime} from './stage.mjs';
import { execFileSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { basename, join, resolve } from 'node:path';
import { EMU_DIR } from '../../tools/emulator/lib.mjs';

const [project, cook] = process.argv.slice(2);
if (!project || !existsSync(join(project, 'GAME.PAK')) || !cook)
  throw new Error('Usage: node tests/emulator/boot.mjs <directory with a cooked platformer GAME.PAK> <p2cook>');
const root = resolve(mkdtempSync('runtime/ps2/build/boot-'));
const stage = join(root, 'stage');
stageRuntime(stage, project);
const template = readFileSync('runtime/ps2/staged.yaml', 'utf8');
if (!template.includes('ldflags: [')) throw new Error('Update the linker flags for the current template');
writeFileSync(join(stage, 'ps2.yaml'), template.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=main", '));

function build(name, argument) {
  writeFileSync(join(stage, 'ps2/ee/bootpath.c'), `int __real_main(int argc, char **argv);
int __wrap_main(int argc, char **argv);
int __wrap_main(int argc, char **argv)
{
    static char path[] = "${argument}";
    static char *arguments[] = {path, 0};
    (void)argc;
    (void)argv;
    return __real_main(1, arguments);
}
`);
  execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, stdio: ['ignore', 2, 2]});
  const out = join(root, name);
  mkdirSync(out);
  copyFileSync(join(stage, 'build/bin/game.elf'), join(out, 'game.elf'));
  return join(out, 'game.elf');
}

const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {stdio: ['ignore', 2, 2]});
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini');
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const original = readFileSync(ini, 'utf8');
const pak = readFileSync(join(project, 'GAME.PAK'));
const usb = build('usb', 'mass:/P2E/game.elf');
// PCSX2 only shows a folder card's directories that match the ELF name ("game").
const CARD_DIRECTORY = 'P2E-game';
const mc = build('mc', `mc0:/${CARD_DIRECTORY}/game.elf`);
// Same device path, but only ROM MCMAN for file reads, no libmc or MCSERV.
const manifest = join(root, 'nosave-project', 'project.p2proj');
execFileSync(cook, ['new', join(root, 'nosave-project'), 'No saves']);
writeFileSync(manifest, JSON.stringify({...JSON.parse(readFileSync(manifest)), features: ['2d', 'audio', 'mmce']}));
execFileSync(cook, ['ps2yaml', manifest, 'runtime/ps2/staged.yaml', join(stage, 'ps2.yaml')]);
const noSave = readFileSync(join(stage, 'ps2.yaml'), 'utf8');
writeFileSync(join(stage, 'ps2.yaml'), noSave.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=main", '));
const readOnly = build('read-only', `mc0:/${CARD_DIRECTORY}/game.elf`);

// Device contents: the whole package, the package without its PAK, or nothing.
const cases = [
  ['usb', usb, 'pak', '--platformer'],
  ['usb without GAME.PAK', usb, 'no pak', '--error', /^Cannot open GAME\.PAK$/],
  ['usb without a device', usb, 'none', '--error', /USB device not ready after 10 s/],
  ['memory card', mc, 'pak', '--platformer'],
  ['memory card without saves', readOnly, 'pak', '--platformer'],
  ['memory card without GAME.PAK', mc, 'no pak', '--error', /^Cannot open GAME\.PAK$/],
];
let failed = 0;
const card = mkdtempSync(join(EMU_DIR, 'pcsx2/memcards/p2e-boot-'));
try {
  for (const [name, elf, contents, mode, message] of cases) {
    const isUsb = elf === usb;
    const elfBytes = readFileSync(elf);
    rmSync(card, {recursive: true, force: true});
    mkdirSync(join(card, CARD_DIRECTORY), {recursive: true});
    writeFileSync(join(card, '_pcsx2_superblock'), superblock());
    let settings = setIni(original, 'Folders', 'MemoryCards', 'memcards');
    settings = setIni(settings, 'MemoryCards', 'Slot1_Enable', 'true');
    settings = setIni(settings, 'MemoryCards', 'Slot1_Filename', basename(card));
    // Also detaches any USB image the source install's settings name.
    settings = setIni(settings, 'USB1', 'Type', isUsb && contents !== 'none' ? 'Msd' : 'None');
    if (!isUsb) {
      writeFileSync(join(card, CARD_DIRECTORY, 'game.elf'), elfBytes);
      if (contents === 'pak') writeFileSync(join(card, CARD_DIRECTORY, 'GAME.PAK'), pak);
    } else if (contents !== 'none') {
      const image = join(root, 'usb.img');
      fatImage(image, [['GAME.ELF', elfBytes], ...(contents === 'pak' ? [['GAME.PAK', pak]] : [])]);
      settings = setIni(settings, 'USB1', 'Msd_ImagePathMsd', image);
    }
    writeFileSync(ini, settings);
    rmSync(log, {force: true});
    console.log(`--- ${name}`);
    instance('launch', '--elf', elf);
    try {
      execFileSync('node', ['tests/emulator/heartbeat.mjs', mode], {stdio: ['ignore', 2, 2]});
      const text = readFileSync(log, 'utf8');
      if (text.includes('P2E card service unavailable')) throw new Error('Save service failed to start');
      for (const line of text.match(/P2E (boot|ready|mem|ERROR) .*/g)?.slice(0, 3) ?? []) console.log(line.trim());
      if (message) {
        const reason = text.match(/P2E ERROR (.+)/)[1].trim();
        if (!message.test(reason)) throw new Error(`Unexpected error: ${reason}`);
      }
    } catch (error) {
      ++failed;
      console.log(`FAIL ${name}: ${error.message}`);
      copyFileSync(log, join(root, `${name.replaceAll(' ', '-')}.log`));
    } finally {
      instance('stop');
    }
  }
} finally {
  writeFileSync(ini, original);
  rmSync(card, {recursive: true, force: true});
}
console.log(failed ? `FAIL ${failed} of ${cases.length} boot cases (${root})` : `PASS ${cases.length} boot cases (${root})`);
process.exit(failed ? 1 : 0);
