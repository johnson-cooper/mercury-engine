// Exercise the real card drivers across cold ELF boots: the console's ROM ones,
// or with "mmce" the PS2SDK ones an MMCE boot loads (see mmce_stack.c).
// Only the disposable folder and file cards below are ever selected. Start with the private VM off.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync,
        rmSync, writeFileSync} from 'node:fs';
import {basename, join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {crc32} from 'node:zlib';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {setIni, superblock} from './card.mjs';
import {stageRuntime} from './stage.mjs';

const [cook, mode] = process.argv.slice(2);
assert(cook && (!mode || ['mmce', 'snapshot'].includes(mode)),
       'Usage: node tests/emulator/saves.mjs <p2cook> [mmce|snapshot]');
const stack = mode === 'mmce';
const snapshot = mode === 'snapshot';
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const original = readFileSync(ini, 'utf8');
assert.match(original, /^ExtraMemory\s*=\s*false\s*$/mi);
assert.match(original, /^EthEnable\s*=\s*false\s*$/mi);
mkdirSync('runtime/ps2/build', {recursive: true});
const root = process.env.P2E_SAVE_RUN ? resolve(process.env.P2E_SAVE_RUN) :
  resolve(mkdtempSync('runtime/ps2/build/saves-'));
if (process.env.P2E_SAVE_RUN) mkdirSync(root);
console.log(root);
const project = join(root, 'fixture');
cpSync('tests/emulator/saves', project, {recursive: true});
stageRuntime(root, project);
let yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
if (stack) {
  assert(yaml.includes('ldflags: ['), 'Update the linker flags for the current template');
  yaml = yaml.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=main,--wrap=open,--wrap=boot_pak_full_path", ');
  copyFileSync('tests/emulator/mmce_stack.c', join(root, 'ps2/ee/mmce_stack.c'));
}
writeFileSync(join(root, 'ps2.yaml'), yaml);
const ninja = process.env.P2E_SAVE_NINJA;
execFileSync('ps2build', [ninja ? 'generate' : 'build', '--toolchain', 'gcc'], {cwd: root, stdio: 'inherit'});
if (ninja) execFileSync(ninja, ['-C', 'build', '-j1'], {cwd: root, stdio: 'inherit'});
const bin = join(root, 'build/bin'), pak = join(bin, 'GAME.PAK');
const cookGame = () => execFileSync(cook, ['cook', join(project, 'project.p2proj'), pak]);
const snapshotScene = join(project, 'scenes/cave.p2scene');
function snapshotFixture(collect) {
  const scene = JSON.parse(readFileSync('tests/emulator/saves/scenes/cave.p2scene', 'utf8'));
  const crystal = scene.entities[0];
  crystal.saved = true;
  crystal.savedStateVersion = 1;
  crystal.components.script.params[0] = collect ? 37 : 0;
  crystal.components.script.params[2] = 1;
  scene.entities.push({
    ...crystal, id: '0200000000000002', name: 'Pooled crystal', enabled: false,
    tag: 'saved-pool', savedStateVersion: 0,
    components: {
      transform2d: {position: [320, 350]},
      spriteRenderer: crystal.components.spriteRenderer
    }
  });
  writeFileSync(snapshotScene, JSON.stringify(scene));
}
if (snapshot) snapshotFixture(true);
cookGame();
const id = readFileSync(pak).readUInt32LE(24).toString(16).toUpperCase().padStart(8, '0');
// PCSX2 filters folder cards by the ELF basename, even across cold starts.
const elf = join(bin, id + '.elf');
copyFileSync(join(bin, 'game.elf'), elf);
const cards = join(EMU_DIR, 'pcsx2/memcards');
mkdirSync(cards, {recursive: true});
const card = mkdtempSync(join(cards, 'p2e-saves-'));
const dir = join(card, 'P2E-' + id);
const first = join(dir, 'slot1a.sav'), second = join(dir, 'slot1b.sav');
const blank = card + '.ps2';
const OK = 1, EMPTY = 2, NO_DEVICE = 4, FULL = 5, IO_ERROR = 6;

// Crystal Run 2's original slot1a, including its version-1 CRC, from the
// pre-migration ROM-driver fixture. No dependency on a previous build.
const legacy = Buffer.alloc(288);
legacy.write('503253560100000077510b4a010000005c1a02b666900acc400000003514ff86', 'hex');
legacy.writeInt32LE(37, 32);
legacy.writeInt32LE(-9, 284);

function expectedSave(sequence, size = 292) {
  const bytes = Buffer.alloc(size);
  legacy.copy(bytes, 0, 0, 24);
  bytes.writeUInt32LE(size > 292 ? 2 : 3, 4);
  bytes.writeUInt32LE(sequence, 12);
  bytes.writeUInt32LE(size - 32, 24);
  bytes.writeUInt16LE(1, 32);
  bytes.writeUInt16LE(256, 34);
  bytes.writeInt32LE(sequence * 37, 36);
  bytes.writeInt32LE(sequence * -9, 288);
  if (size > 292) {
    bytes.writeUInt16LE(0xfffe, 292); // optional record fills the remaining space
    bytes.writeUInt16LE(size - 296, 294);
  }
  bytes.writeUInt32LE(crc32(bytes), 28);
  return bytes;
}

async function run(label, load, score, save, device = card) {
  let config = setIni(original, 'Folders', 'MemoryCards', 'memcards');
  config = setIni(config, 'MemoryCards', 'Slot1_Filename', basename(device || card));
  config = setIni(config, 'MemoryCards', 'Slot1_Enable', String(!!device));
  config = setIni(config, 'MemoryCards', 'Slot2_Enable', 'false');
  writeFileSync(ini, config);
  rmSync(log, {force: true});
  let text = '';
  try {
    instance('launch', '--elf', elf);
    const deadline = Date.now() + 35000;
    while (Date.now() < deadline) {
      await delay(250);
      if (!existsSync(log)) continue;
      text = readFileSync(log, 'utf8');
      if (/P2E ERROR/.test(text)) break;
      // The VM flushes folder cards to the host after the guest sees success.
      if (/P2E heartbeat frame=120 /.test(text) &&
          (!text.includes('P2E save slot=1 status=1') || text.includes('FolderMcd: Done!'))) break;
    }
  } finally {
    if (existsSync(log)) text = readFileSync(log, 'utf8');
    writeFileSync(join(root, label + '.log'), text);
    instance('stop');
  }
  console.log(label, ...(text.match(/(?:P2E (?:save|load|ERROR|scripts|card)|Crystal) .+/g) ?? []));
  assert.doesNotMatch(text, /P2E (ERROR|scripts unresolved|card service unavailable)/);
  if (stack) assert.match(text, /P2E boot mmce0:\/P2E\/game\.elf device=mmce/);
  if (save === OK) assert.match(text, /FolderMcd: Done!/);
  assert.match(text, /P2E heartbeat frame=120 updates=\d+ dropped=0 pad=1 /);
  const expected = ['P2E load slot=1 status=' + load,
    'Crystal cave scene=1 score=' + score + ' depth=' + (-9 * score / 37)];
  if (save) expected.push('Crystal timer score=' + (score + 37) + ' depth=' + (-9 * (score / 37 + 1)),
                          'P2E save slot=1 status=' + save);
  assert.deepEqual(text.match(/(?:P2E (?:save|load)|Crystal) .+/g), expected);
  // Frame zero and each synchronous request are excluded from the first window.
  assert(text.includes('P2E perf v=1 frame=' + (save ? 62 : 61) + ' scene=1 frames=60 '));
  return text;
}

async function checkSnapshots() {
  const fresh = await run('snapshot-save', EMPTY, 0, OK);
  assert.match(fresh, /Snapshot position=320 state=17 pool=0 health=0/);
  const saved = readFileSync(first);
  assert.equal(saved.readUInt32LE(4), 3);
  assert.equal(saved.length, 492);
  snapshotFixture(false);
  cookGame();
  const restored = await run('snapshot-restart', OK, 37);
  assert.match(restored, /Snapshot position=444 state=386 pool=555 health=21/);
  const times = Array.from(fresh.matchAll(/save_us=(\d+)/g), m => Number(m[1]));
  assert(Math.max(...times) > 0, 'Missing save service timing');
  console.log('PASS cold snapshot restore, %d bytes, peak save/load service window %d us',
              saved.length, Math.max(...times));
}

async function checkLegacyAndRecovery() {
  await run('fresh', EMPTY, 0, OK);
  const older = readFileSync(first);
  assert.deepEqual(older, expectedSave(1));
  assert(!existsSync(second));
  const info = readFileSync(join(dir, 'icon.sys'));
  assert.equal(info.length, 964);
  assert.equal(info.toString('ascii', 0, 4), 'PS2D');
  const title = new TextDecoder('shift_jis').decode(info.subarray(192, 260)).split('\0')[0];
  assert.equal(title.normalize('NFKC'), 'Crystal Run 2');
  const icon = readFileSync(join(dir, 'crystal.icn'));
  for (const offset of [260, 324, 388])
    assert.equal(info.toString('ascii', offset, offset + 64).split('\0')[0], 'crystal.icn');
  assert.equal(icon.readUInt32LE(0), 0x10000);
  assert.equal(icon.readUInt32LE(16), 24);
  assert.equal(icon.readUInt16LE(icon.length - 4), 128 * 128);
  // Customize the background and one vertex colour. Later saves must leave
  // the two browser files alone, even when they differ from the defaults.
  info[16] ^= 1;
  icon[40] ^= 1;
  writeFileSync(join(dir, 'icon.sys'), info);
  writeFileSync(join(dir, 'crystal.icn'), icon);
  await run('restart', OK, 37, OK);
  assert.deepEqual(readFileSync(join(dir, 'icon.sys')), info);
  assert.deepEqual(readFileSync(join(dir, 'crystal.icn')), icon);
  assert.deepEqual(readFileSync(first), older);
  const newer = readFileSync(second);
  assert.deepEqual(newer, expectedSave(2));
  console.log(basename(dir), readdirSync(dir).join(' '));
  rmSync(second);
  writeFileSync(first, legacy);
  await run('migrate', OK, 37, OK);
  assert.deepEqual(readFileSync(first), legacy);
  assert.deepEqual(readFileSync(second), newer);
  // Re-cook with collection disabled so inspecting a save cannot repair it.
  const scene = join(project, 'scenes/cave.p2scene');
  const cave = JSON.parse(readFileSync(scene, 'utf8'));
  cave.entities[0].components.script.params[0] = 0;
  writeFileSync(scene, JSON.stringify(cave));
  cookGame();
  await run('latest', OK, 74);
  const maximum = expectedSave(2, 2048);
  writeFileSync(second, maximum);
  await run('maximum', OK, 74);
  writeFileSync(second, Buffer.concat([maximum, Buffer.of(1)]));
  await run('trailing', OK, 37);
  newer[40] ^= 1;
  writeFileSync(second, newer);
  await run('fallback', OK, 37);
  assert.deepEqual(readFileSync(first), legacy);
  writeFileSync(first, older);
  copyFileSync('tests/emulator/saves/scenes/cave.p2scene', scene);
  cookGame();
  await run('absent', NO_DEVICE, 0, NO_DEVICE, null);
  writeFileSync(blank, Buffer.alloc(8192 * 1056, 0xff), {flag: 'wx'});
  try {
    await run('unformatted', NO_DEVICE, 0, NO_DEVICE, blank);
    assert(readFileSync(blank).equals(Buffer.alloc(8192 * 1056, 0xff)));
  } finally {
    rmSync(blank);
  }
  const full = mkdtempSync(join(cards, 'p2e-full-'));
  try {
    writeFileSync(join(full, '_pcsx2_superblock'), superblock());
    const filler = join(full, 'fill-' + id);
    mkdirSync(filler);
    // PCSX2 exposes 7,999 data clusters on an 8 MiB folder card. Leave
    // room for the root and filler directory, too little for a new save.
    writeFileSync(join(filler, 'data.bin'), Buffer.alloc(7992 * 1024));
    await run('full', EMPTY, 0, FULL, full);
    assert(!existsSync(join(full, basename(dir))));
  } finally {
    rmSync(full, {recursive: true, force: true});
  }
  // Simulate an interrupted initial setup. A retry also replaces the
  // damaged save, keeping the good copy and rebuilding both browser files.
  writeFileSync(join(dir, 'icon.sys'), info.subarray(0, 32));
  rmSync(join(dir, 'crystal.icn'));
  await run('repair', OK, 37, OK);
  info[16] ^= 1;
  icon[40] ^= 1;
  assert.deepEqual(readFileSync(join(dir, 'icon.sys')), info);
  assert.deepEqual(readFileSync(join(dir, 'crystal.icn')), icon);
  // A directory occupying the next file's name must not be overwritten.
  rmSync(second);
  mkdirSync(second);
  writeFileSync(join(second, 'keep'), 'occupied');
  await run('blocked', OK, 37, IO_ERROR);
  assert.deepEqual(readFileSync(first), older);
  assert.equal(readFileSync(join(second, 'keep'), 'utf8'), 'occupied');
  console.log('PASS saves, reload, recovery, browser files and card errors');
}

try {
  writeFileSync(join(card, '_pcsx2_superblock'), superblock());
  if (snapshot) await checkSnapshots();
  else await checkLegacyAndRecovery();
} finally {
  writeFileSync(ini, original);
  rmSync(card, {recursive: true, force: true});
}
