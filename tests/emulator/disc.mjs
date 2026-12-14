// Boot ISO images written by `p2cook export` in this worktree's private PCSX2
// instance: the streaming walk (level changes, streamed music, saves), the
// platformer template, a disc without GAME.PAK, and failing reads. The instance
// must be set up and stopped. Run from the repository root.
//   node tests/emulator/disc.mjs <p2cook> [walk|platformer|missing|retry|unreadable ...]
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {basename, join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {setIni, superblock} from './card.mjs';
import {stageRuntime} from './stage.mjs';
import {fields, fixture, judge} from './streams.mjs';

const [cook, ...chosen] = process.argv.slice(2);
const all = ['walk', 'platformer', 'missing', 'retry', 'unreadable'];
assert(cook && chosen.every(c => all.includes(c)), `Usage: node tests/emulator/disc.mjs <p2cook> [${all.join('|')} ...]`);
const cases = chosen.length ? chosen : all;
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const original = readFileSync(ini, 'utf8');
assert.match(original, /^ExtraMemory\s*=\s*false\s*$/mi);
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/disc-'));
console.log(root);

// A disc passes its own argv[0], so these ELFs keep the shipping main().
function build(name, source, wrap, defines = []) {
  const stage = join(root, 'stage-' + name);
  stageRuntime(stage);
  let yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
  assert(yaml.includes('ldflags: ['), 'Update the linker flags for the current template');
  if (source) {
    copyFileSync(join('tests/emulator', source), join(stage, 'ps2/ee', source));
    yaml = yaml.replace('ldflags: [', `ldflags: ["-Wl,--wrap=${wrap}", `);
  }
  if (defines.length) yaml = yaml.replace('    ldflags:', `    defines: [${defines.join(', ')}]\n    ldflags:`);
  writeFileSync(join(stage, 'ps2.yaml'), yaml);
  const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
  assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');
  return join(stage, 'build/bin/game.elf');
}

function exportIso(project, elf) {
  const iso = join(project, 'game.iso');
  execFileSync(cook, ['export', join(project, 'project.p2proj'), iso, '--elf', elf], {encoding: 'utf8'});
  return iso;
}

const card = mkdtempSync(join(EMU_DIR, 'pcsx2/memcards/p2e-disc-'));
async function run(name, iso, finished, seconds) {
  rmSync(card, {recursive: true, force: true});
  mkdirSync(card);
  writeFileSync(join(card, '_pcsx2_superblock'), superblock());
  let settings = setIni(original, 'Folders', 'MemoryCards', 'memcards');
  settings = setIni(settings, 'MemoryCards', 'Slot1_Filename', basename(card));
  settings = setIni(settings, 'MemoryCards', 'Slot1_Enable', 'true');
  settings = setIni(settings, 'MemoryCards', 'Slot2_Enable', 'false');
  settings = setIni(settings, 'USB1', 'Type', 'None');
  writeFileSync(ini, settings);
  rmSync(log, {force: true});
  instance('launch', '--iso', iso);
  let text = '';
  try {
    const deadline = Date.now() + seconds * 1000;
    while (Date.now() < deadline) {
      await delay(500);
      if (!existsSync(log)) continue;
      text = readFileSync(log, 'utf8');
      if (/P2E ERROR/.test(text) || finished.test(text)) break;
    }
  } finally {
    instance('stop');
    writeFileSync(join(root, name + '.log'), text);
  }
  return text.split(/\r?\n/).map(line => line.replace(/^\[[^\]]*\]\s*/, ''));
}

// What every disc boot must log: the disc path, and a drive that reported a type.
function onDisc(lines) {
  // PCSX2 passes "cdrom0:GAME.ELF;1"; a console's browser adds the backslash.
  assert(lines.some(l => /^P2E boot cdrom0:\\?GAME\.ELF;1 device=disc$/.test(l)), 'Not booted as a disc');
  const type = lines.find(l => l.startsWith('P2E disc type='));
  assert(type, 'No disc type');
  console.log(type);
}

const demo = (folder, template) => {
  const project = join(root, folder);
  execFileSync(cook, ['new', project, 'Disc test', template], {encoding: 'utf8'});
  return project;
};

let failed = 0;
try {
  let plain;
  const shipping = () => plain ??= build('plain');
  for (const name of cases) {
    console.log('---', name);
    try {
      if (name === 'walk') {
        const project = join(root, name);
        // Larger than the 9 MiB buffer, so scene groups are read while it plays.
        fixture(project, {long: 420, quads: 60});
        const iso = exportIso(project, build(name, 'streaming.c', 'p2e_world_update'));
        const lines = await run(name, iso, /P2E stream done[\s\S]*P2E audio [\s\S]*P2E audio /, 200);
        onDisc(lines);
        const pak = join(project, 'walk.pak');
        execFileSync(cook, ['cook', join(project, 'project.p2proj'), pak], {encoding: 'utf8'});
        const bytes = readFileSync(pak);
        assert(bytes.length > 9 * 1024 * 1024, 'The fixture must not fit the buffer');
        judge(name, lines, bytes.length, bytes.readUInt32LE(28));
      } else if (name === 'platformer') {
        const lines = await run(name, exportIso(demo(name, 'platformer'), shipping()),
                                /P2E heartbeat frame=300 /, 90);
        onDisc(lines);
        assert(!lines.some(l => /P2E (ERROR|card service unavailable)/.test(l)));
        const beats = lines.filter(l => l.startsWith('P2E heartbeat ')).map(fields);
        assert(beats.length >= 2 && beats.at(-1).updates > beats[0].updates && beats.at(-1).pad === 1);
        console.log(`PASS platformer: frame ${beats.at(-1).frame} with a pad from the disc image`);
      } else if (name === 'missing') {
        const iso = exportIso(demo(name, 'platformer'), shipping());
        const image = readFileSync(iso);
        const at = image.indexOf('GAME.PAK;1', 20 * 2048);
        assert(at > 0 && at < 21 * 2048, 'No directory record for GAME.PAK');
        image.write('GAME.PAX;1', at);
        writeFileSync(iso, image);
        const lines = await run(name, iso, /P2E ERROR/, 90);
        onDisc(lines);
        assert(lines.includes('P2E ERROR Cannot open GAME.PAK'), 'Expected a missing PAK error');
        console.log('PASS missing: a disc without GAME.PAK says so');
      } else {
        const fails = name === 'retry' ? 2 : 1000;
        const elf = build(name, 'faults.c', 'read', [`P2E_FAIL_READS=${fails}`]);
        const lines = await run(name, exportIso(demo(name, 'platformer'), elf),
                                /P2E heartbeat frame=60 /, 90);
        onDisc(lines);
        const retries = lines.filter(l => l.startsWith('P2E read retry '));
        assert.equal(retries.length, 2);
        if (name === 'retry') {
          assert(!lines.some(l => l.startsWith('P2E ERROR')));
          assert(lines.some(l => l.startsWith('P2E heartbeat frame=60 ')));
          console.log('PASS retry: two failed reads are read again');
        } else {
          assert(lines.includes('P2E ERROR GAME.PAK read failed after 3 attempts'));
          console.log('PASS unreadable: three failed reads stop with the reason');
        }
      }
    } catch (error) {
      ++failed;
      console.log(`FAIL ${name}: ${error.message}`);
    }
  }
} finally {
  writeFileSync(ini, original);
  rmSync(card, {recursive: true, force: true});
}
console.log(failed ? `FAIL ${failed} of ${cases.length} (${root})` : `PASS disc: ${cases.join(' ')} (${root})`);
process.exit(failed ? 1 : 0);
