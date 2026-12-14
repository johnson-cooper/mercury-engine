// Scene groups, texture residency and streamed music, in this worktree's private
// PCSX2 instance, booting from host:, an emulated USB stick and a folder memory
// card. The instance must be set up and stopped. Run from the repository root.
//   node tests/emulator/streaming.mjs <p2cook> [host|usb|mc|damaged ...]
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {basename, join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {setIni, superblock} from './card.mjs';
import {fatImage} from './fat.mjs';
import {stageRuntime} from './stage.mjs';
import {fixture, judge} from './streams.mjs';

const [cook, ...chosen] = process.argv.slice(2);
assert(cook, 'Usage: node tests/emulator/streaming.mjs <p2cook> [host|usb|mc|damaged ...]');
const cases = chosen.length ? chosen : ['host', 'usb', 'mc', 'damaged'];
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const original = readFileSync(ini, 'utf8');
assert.match(original, /^ExtraMemory\s*=\s*false\s*$/mi);
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/stream-'));
console.log(root);

const stage = join(root, 'stage');
stageRuntime(stage);
copyFileSync('tests/emulator/streaming.c', join(stage, 'ps2/ee/streaming.c'));
const template = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(template.includes('ldflags: ['), 'Update the linker flags for the current template');
writeFileSync(join(stage, 'ps2.yaml'),
              template.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update,--wrap=main", '));

// PCSX2 only starts an ELF from host:, so main() is handed a launcher's argv[0].
function build(argument) {
  writeFileSync(join(stage, 'ps2/ee/bootpath.c'), `int __real_main(int argc, char **argv);
int __wrap_main(int argc, char **argv);
int __wrap_main(int argc, char **argv)
{
    ${argument ? `static char path[] = "${argument}";
    static char *arguments[] = {path, 0};
    (void)argc;
    (void)argv;
    return __real_main(1, arguments);` : 'return __real_main(argc, argv);'}
}
`);
  const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
  assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');
  return join(stage, 'build/bin/game.elf');
}

async function run(name, elf, settings, finished, seconds) {
  writeFileSync(ini, settings);
  rmSync(log, {force: true});
  instance('launch', '--elf', elf);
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

const cards = join(EMU_DIR, 'pcsx2/memcards');
const card = mkdtempSync(join(cards, 'p2e-stream-'));
let failed = 0;
try {
  for (const name of cases) {
    console.log('---', name);
    const onCard = name === 'mc';
    const project = join(root, name);
    // A card holds 8 MB: smaller music and meshes there.
    fixture(project, onCard ? {long: 12, quads: 24} : {long: 420, quads: 60});
    const pak = join(project, 'GAME.PAK');
    execFileSync(cook, ['cook', join(project, 'project.p2proj'), pak]);
    const bytes = readFileSync(pak);
    const gameId = bytes.readUInt32LE(24).toString(16).toUpperCase().padStart(8, '0');
    const resident = bytes.readUInt32LE(28);
    if (!onCard) assert(bytes.length > 9 * 1024 * 1024, 'The fixture must not fit the buffer');

    rmSync(card, {recursive: true, force: true});
    mkdirSync(card);
    writeFileSync(join(card, '_pcsx2_superblock'), superblock());
    let settings = setIni(original, 'Folders', 'MemoryCards', 'memcards');
    settings = setIni(settings, 'MemoryCards', 'Slot1_Filename', basename(card));
    settings = setIni(settings, 'MemoryCards', 'Slot1_Enable', 'true');
    settings = setIni(settings, 'MemoryCards', 'Slot2_Enable', 'false');
    settings = setIni(settings, 'USB1', 'Type', name === 'usb' ? 'Msd' : 'None');
    try {
      let elf;
      if (name === 'usb') {
        elf = build('mass:/P2E/game.elf');
        const image = join(project, 'usb.img');
        fatImage(image, [['GAME.ELF', readFileSync(elf)], ['GAME.PAK', bytes]]);
        settings = setIni(settings, 'USB1', 'Msd_ImagePathMsd', image);
      } else if (onCard) {
        // PCSX2 shows a folder card's directories that carry the ELF's name.
        elf = build(`mc0:/P2E-${gameId}/${gameId}.elf`);
        const directory = join(card, 'P2E-' + gameId);
        mkdirSync(directory);
        copyFileSync(pak, join(directory, 'GAME.PAK'));
        const named = join(project, gameId + '.elf');
        copyFileSync(elf, named);
        copyFileSync(named, join(directory, gameId + '.elf'));
        elf = named;
      } else {
        // host:, with PCSX2 filtering the save folder by the ELF basename.
        const built = build(null);
        elf = join(project, gameId + '.elf');
        copyFileSync(built, elf);
      }

      if (name === 'damaged') {
        // A group is checked when it arrives: shrink one batch sphere of the
        // second scene's mesh to nothing.
        const count = bytes.readUInt32LE(8), entries = bytes.readUInt32LE(16);
        const meshes = [];
        for (let i = 0; i < count; ++i) {
          const at = entries + i * 24;
          if (bytes.readUInt32LE(at + 8) === 2 && bytes.readUInt32LE(at + 12) >= resident)
            meshes.push(bytes.readUInt32LE(at + 12));
        }
        assert.equal(meshes.length, 5, 'Each scene has a mesh of its own');
        const mesh = meshes[1], spheres = mesh + bytes.readUInt32LE(mesh + 32);
        bytes.writeFloatLE(0, spheres + 12);
        writeFileSync(pak, bytes);
        const lines = await run(name, elf, settings, /P2E ERROR/, 60);
        const error = lines.find(l => l.startsWith('P2E ERROR'));
        assert.equal(error, 'P2E ERROR Mesh batch bounds do not contain the vertices');
        assert(lines.some(l => l.startsWith('P2E stream step=1 ')), 'The first scene should have run');
        console.log('PASS damaged: a bad mesh stops the game when its group arrives');
        continue;
      }
      // Long enough for one more heartbeat after the walk.
      const lines = await run(name, elf, settings, /P2E stream done[\s\S]*P2E audio [\s\S]*P2E audio /, 150);
      judge(name, lines, bytes.length, resident);
    } catch (error) {
      ++failed;
      console.log(`FAIL ${name}: ${error.message}`);
    }
  }
} finally {
  writeFileSync(ini, original);
  rmSync(card, {recursive: true, force: true});
}
console.log(failed ? `FAIL ${failed} of ${cases.length} (${root})` : `PASS streaming: ${cases.join(' ')} (${root})`);
process.exit(failed ? 1 : 0);
