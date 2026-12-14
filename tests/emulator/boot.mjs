// Boot the platformer as if it had been started from a USB stick or a memory card,
// using PCSX2's emulated mass storage device and folder memory card.
//   node tests/emulator/boot.mjs <cooked platformer directory>
// Needs ps2build on PATH and this worktree's instance set up and stopped.
//
// PCSX2 can only start an ELF from host:, so each test ELF wraps main() to pass
// the argv[0] a launcher would pass. Everything after that (IOP reset, drivers,
// device wait, GAME.PAK) is the shipping code. The private INI is restored.
import { execFileSync } from 'node:child_process';
import { copyFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { EMU_DIR } from '../../tools/emulator/lib.mjs';

const project = process.argv[2];
if (!project || !existsSync(join(project, 'GAME.PAK')))
  throw new Error('Usage: node tests/emulator/boot.mjs <directory with a cooked platformer GAME.PAK>');
const root = resolve(mkdtempSync('runtime/ps2/build/boot-'));
const stage = join(root, 'stage');
mkdirSync(join(stage, 'ps2'), {recursive: true});
cpSync('runtime/common', join(stage, 'common'), {recursive: true});
cpSync('runtime/ps2/ee', join(stage, 'ps2/ee'), {recursive: true});
cpSync('runtime/ps2/iop', join(stage, 'ps2/iop'), {recursive: true});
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

/** A 32 MiB MBR disk with one FAT16 partition holding /P2E/<files> (8.3 names). */
function fatImage(path, files) {
  const SECTOR = 512, START = 2048, TOTAL = 65536, PER_CLUSTER = 4, FAT_SECTORS = 64, ROOT_SECTORS = 32;
  const image = Buffer.alloc((START + TOTAL) * SECTOR);
  image.writeUInt8(0x06, 446 + 4);
  image.writeUInt32LE(START, 446 + 8);
  image.writeUInt32LE(TOTAL, 446 + 12);
  image.writeUInt16LE(0xaa55, 510);
  const boot = image.subarray(START * SECTOR);
  boot.set([0xeb, 0x3c, 0x90]);
  boot.write('P2ETEST ', 3);
  boot.writeUInt16LE(SECTOR, 11);
  boot.writeUInt8(PER_CLUSTER, 13);
  boot.writeUInt16LE(1, 14);
  boot.writeUInt8(2, 16);
  boot.writeUInt16LE(ROOT_SECTORS * 16, 17);
  boot.writeUInt8(0xf8, 21);
  boot.writeUInt16LE(FAT_SECTORS, 22);
  boot.writeUInt32LE(START, 28);
  boot.writeUInt32LE(TOTAL, 32);
  boot.writeUInt8(0x29, 38);
  boot.write('P2E TEST   FAT16   ', 43);
  boot.writeUInt16LE(0xaa55, 510);
  const fat = boot.subarray(SECTOR, (1 + FAT_SECTORS) * SECTOR);
  fat.writeUInt16LE(0xfff8, 0);
  fat.writeUInt16LE(0xffff, 2);
  const rootDir = boot.subarray((1 + 2 * FAT_SECTORS) * SECTOR);
  const data = rootDir.subarray(ROOT_SECTORS * SECTOR);
  let next = 2;
  function allocate(bytes) {
    const count = Math.max(1, Math.ceil(bytes.length / (PER_CLUSTER * SECTOR)));
    const first = next;
    for (let i = 0; i < count; ++i, ++next) fat.writeUInt16LE(i + 1 < count ? next + 1 : 0xffff, next * 2);
    bytes.copy(data, (first - 2) * PER_CLUSTER * SECTOR);
    return first;
  }
  function entry(name, attribute, cluster, size) {
    const [base, extension = ''] = name.split('.');
    const e = Buffer.alloc(32);
    e.write(base.padEnd(8) + extension.padEnd(3), 0);
    e.writeUInt8(attribute, 11);
    e.writeUInt16LE(cluster, 26);
    e.writeUInt32LE(size, 28);
    return e;
  }
  const directory = next;
  const listing = Buffer.alloc(PER_CLUSTER * SECTOR);
  allocate(listing);
  entry('.', 0x10, directory, 0).copy(listing, 0);
  entry('..', 0x10, 0, 0).copy(listing, 32);
  files.forEach(([name, bytes], i) => entry(name, 0x20, allocate(bytes), bytes.length).copy(listing, 64 + i * 32));
  listing.copy(data, (directory - 2) * PER_CLUSTER * SECTOR);
  entry('P2E', 0x10, directory, 0).copy(rootDir, 0);
  fat.copy(boot, (1 + FAT_SECTORS) * SECTOR);
  writeFileSync(path, image);
}

function setIni(text, section, key, value) {
  const lines = text.split(/\r?\n/);
  let start = lines.indexOf(`[${section}]`);
  if (start < 0) { lines.push('', `[${section}]`); start = lines.length - 1; }
  for (let i = start + 1; i < lines.length && !lines[i].startsWith('['); i++) {
    if (lines[i].split('=')[0].trim() === key) { lines[i] = `${key} = ${value}`; return lines.join('\n'); }
  }
  lines.splice(start + 1, 0, `${key} = ${value}`);
  return lines.join('\n');
}

/** A folder card is unformatted until it has a superblock. Standard 8 MB card values. */
function superblock() {
  const s = Buffer.alloc(0x2000);
  s.write('Sony PS2 Memory Card Format 1.2.0.0', 0);
  [[0x28, 512], [0x2a, 2], [0x2c, 16], [0x2e, 0xff00]].forEach(([at, v]) => s.writeUInt16LE(v, at));
  [[0x30, 8192], [0x34, 41], [0x38, 8135], [0x40, 1023], [0x44, 1022], [0x50, 8]]
    .forEach(([at, v]) => s.writeUInt32LE(v, at));
  s.fill(0xff, 0xd0, 0x150);
  s.writeUInt8(2, 0x150);
  s.writeUInt8(0x2b, 0x151);
  return s;
}

const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {stdio: ['ignore', 2, 2]});
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini');
const card = join(EMU_DIR, 'pcsx2/memcards/p2e-boot.ps2');
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const original = readFileSync(ini, 'utf8');
const pak = readFileSync(join(project, 'GAME.PAK'));
const usb = build('usb', 'mass:/P2E/game.elf');
// PCSX2 only shows a folder card's directories that match the ELF name ("game").
const CARD_DIRECTORY = 'P2E-game';
const mc = build('mc', `mc0:/${CARD_DIRECTORY}/game.elf`);

// Device contents: the whole package, the package without its PAK, or nothing.
const cases = [
  ['usb', usb, 'pak', '--platformer'],
  ['usb without GAME.PAK', usb, 'no pak', '--error', /^Cannot open GAME\.PAK$/],
  ['usb without a device', usb, 'none', '--error', /USB device not ready after 10 s/],
  ['memory card', mc, 'pak', '--platformer'],
  ['memory card without GAME.PAK', mc, 'no pak', '--error', /^Cannot open GAME\.PAK$/],
];
let failed = 0;
try {
  for (const [name, elf, contents, mode, message] of cases) {
    const isUsb = elf === usb;
    const elfBytes = readFileSync(elf);
    rmSync(card, {recursive: true, force: true});
    mkdirSync(join(card, CARD_DIRECTORY), {recursive: true});
    writeFileSync(join(card, '_pcsx2_superblock'), superblock());
    let settings = setIni(original, 'MemoryCards', 'Slot1_Enable', 'true');
    settings = setIni(settings, 'MemoryCards', 'Slot1_Filename', 'p2e-boot.ps2');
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
