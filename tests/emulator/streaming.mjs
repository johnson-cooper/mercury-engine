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

const id = n => 'feed0000' + n.toString(16).padStart(8, '0');

function wav(rate, seconds, period) {
  const samples = rate * seconds, out = Buffer.alloc(44 + samples * 2);
  out.write('RIFF');
  out.writeUInt32LE(out.length - 8, 4);
  out.write('WAVEfmt ', 8);
  [[16, 16], [24, rate], [28, rate * 2], [40, samples * 2]].forEach(([at, v]) => out.writeUInt32LE(v, at));
  [[20, 1], [22, 1], [32, 2], [34, 16]].forEach(([at, v]) => out.writeUInt16LE(v, at));
  out.write('data', 36);
  for (let i = 0; i < samples; ++i) out.writeInt16LE(Math.round((i % period) / period * 8000 - 4000), 44 + i * 2);
  return out;
}

function tga(size, colour) {
  const out = Buffer.alloc(18 + size * size * 4);
  out[2] = 2;
  out.writeUInt16LE(size, 12);
  out.writeUInt16LE(size, 14);
  out[16] = 32;
  out[17] = 0x28;
  for (let y = 0; y < size; ++y)
    for (let x = 0; x < size; ++x) {
      const dim = ((x >> 4) ^ (y >> 4)) & 1 ? 1 : 0.45;
      out.set([...colour.map(c => Math.round(c * dim)), 255], 18 + (y * size + x) * 4);
    }
  return out;
}

// A flat grid facing +z: n * n * 6 vertices.
function grid(n) {
  let out = '';
  for (let y = 0; y <= n; ++y)
    for (let x = 0; x <= n; ++x) out += `v ${2 * x / n - 1} ${2 * y / n - 1} 0\nvt ${x / n} ${y / n}\n`;
  for (let y = 0; y < n; ++y)
    for (let x = 0; x < n; ++x) {
      const a = y * (n + 1) + x + 1, c = a + n + 1;
      out += `f ${a}/${a} ${a + 1}/${a + 1} ${c + 1}/${c + 1} ${c}/${c}\n`;
    }
  return out;
}

// Scenes A..E with their own texture and mesh; see streaming.c for the walk.
// `long` seconds of 48 kHz music make the file larger than the 9 MiB buffer.
function fixture(folder, {long, quads}) {
  const assets = join(folder, 'assets');
  mkdirSync(join(folder, 'scenes'), {recursive: true});
  mkdirSync(assets, {recursive: true});
  const add = (file, bytes, n) => {
    writeFileSync(join(assets, file), bytes);
    writeFileSync(join(assets, file + '.meta'), JSON.stringify({id: id(n)}));
    return id(n);
  };
  writeFileSync(join(folder, 'project.p2proj'), JSON.stringify(
    {format: 'p2proj', version: 1, name: 'Streams', id: id(0x100), startupScene: 'scenes/a.p2scene'}));
  const big = add('long.wav', wav(48000, long, 96), 1);
  const short = add('short.wav', wav(44100, 12, 100), 2); // 0.3 MiB of ADPCM, loops after 12 s
  const loop = add('loop.wav', wav(22050, 2, 70), 3);
  const effect = add('effect.wav', wav(8000, 1, 20), 4);
  const music = {a: big, b: big, c: short, d: loop};
  const colours = [[40, 40, 220], [40, 220, 40], [220, 40, 40], [40, 220, 220], [220, 40, 220]];
  ['a', 'b', 'c', 'd', 'e'].forEach((name, i) => {
    const texture = add(`${name}.tga`, tga(256, colours[i]), 0x10 + i);
    const mesh = add(`${name}.obj`, grid(quads - i), 0x20 + i); // meshes differ, so groups do
    const entity = (n, label, components) => ({id: id(0x1000 * (i + 1) + n), name: label, components});
    const entities = [
      entity(1, 'Camera', {transform3d: {position: [0, 0, 3]}, camera: {fovY: 60, near: 0.1, far: 50}}),
      entity(2, 'Own', {transform3d: {position: [0, 0, 0]}, meshRenderer: {mesh, texture, color: [255, 255, 255, 255]}}),
    ];
    // The cooker takes the scenes reachable from the first: far-away exits.
    if (name === 'a')
      ['b', 'c', 'd', 'e'].forEach((other, k) => entities.push(entity(3 + k, 'Exit ' + other, {
        transform3d: {position: [1000 + 10 * k, 1000, 1000]},
        trigger: {kind: 'goal', scene: `scenes/${other}.p2scene`, sound: effect},
      })));
    writeFileSync(join(folder, `scenes/${name}.p2scene`), JSON.stringify(
      {format: 'p2scene', version: 1, name, clearColor: [i + 1, 20, 40, 255], music: music[name], entities}));
  });
}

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

const fields = line => Object.fromEntries([...line.matchAll(/(\w+)=(\d+)/g)].map(m => [m[1], Number(m[2])]));

function judge(name, lines, pakBytes, resident) {
  const text = lines.join('\n');
  console.log(lines.filter(l => /P2E (group|textures|save|stream|ERROR)/.test(l)).join('\n'));
  assert.doesNotMatch(text, /P2E (ERROR|scripts unresolved|card service unavailable)/);
  assert.match(text, /P2E stream done/, 'The walk did not finish');

  const all = prefix => lines.filter(l => l.startsWith(prefix)).map(fields);
  const steps = all('P2E stream step='), loads = all('P2E group load'), releases = all('P2E group release');
  const textures = all('P2E textures'), audio = all('P2E audio'), memory = all('P2E mem ');
  // A A' B A B C C(restart) D C E A: ten changes of group, one restart.
  assert.equal(steps.length, 9);
  const scenes = [loads[0].scene, ...steps.map(s => s.scene)];
  const changes = scenes.filter((s, i) => i === 0 || s !== scenes[i - 1]);
  assert.deepEqual(loads.map(l => l.scene), changes, 'A group load per change of scene, none for a restart');
  assert.deepEqual(releases.map(l => l.scene), changes.slice(0, -1), 'Each group is released once replaced');
  assert.deepEqual(textures.map(t => t.scene), changes);
  for (const t of textures) assert.deepEqual([t.count, t.tex_bytes], [1, 32 * 8192], 'Only the scene\'s texture');
  for (const line of memory) assert(line.pak <= 9 * 1024 * 1024);
  assert(memory.some(m => loads.some(l => m.pak >= resident + l.bytes && m.pak < resident + l.bytes + 64)),
         'P2E mem reports the resident part plus the group');

  const last = audio.at(-1);
  assert(last, 'No stream status');
  assert.equal(last.underruns, 0, 'Underruns');
  assert.equal(last.read_errors, 0, 'Read errors');
  // A(long), C(short), C again after D, A after E. B and the restart keep it.
  assert.equal(last.starts, 4, 'Stream starts');
  assert(last.loops >= 1, 'The music never looped');
  for (let i = 1; i < audio.length; ++i) assert(audio[i].played >= audio[i - 1].played);
  // It advances through every load while the same stream stays on.
  let advanced = 0;
  for (let i = 1; i < audio.length; ++i)
    if (audio[i].starts === audio[i - 1].starts && audio[i].scene !== audio[i - 1].scene &&
        audio[i].played > audio[i - 1].played) ++advanced;
  assert(advanced >= 2, 'The stream did not carry on across scene changes');
  assert(last.played > 600 * 1024, 'Too little was played');
  assert.equal(lines.filter(l => /P2E save slot=0 status=1$/.test(l)).length, 4, 'Four saves while streaming');
  console.log(`PASS ${name}: file ${pakBytes} bytes, resident ${resident}, ${loads.length} group loads ` +
              `(${Math.max(...loads.map(l => l.us))} us at most), played ${last.played}, loops ${last.loops}, ` +
              `underruns ${last.underruns}, ${last.iop_free} bytes of IOP memory free`);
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
