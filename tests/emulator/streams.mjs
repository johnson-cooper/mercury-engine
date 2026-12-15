// The streaming fixture and what a walk through it must show, shared by
// streaming.mjs (files), disc.mjs (ISO images) and mmce.mjs (MMCE IOP stack).
import assert from 'node:assert/strict';
import {mkdirSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';

const id = n => 'feed0000' + n.toString(16).padStart(8, '0');

export function wav(rate, seconds, period) {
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
export function fixture(folder, {long, quads, textureSize = 256}) {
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
    const texture = add(`${name}.tga`, tga(textureSize, colours[i]), 0x10 + i);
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

export const fields = line => Object.fromEntries([...line.matchAll(/(\w+)=(\d+)/g)].map(m => [m[1], Number(m[2])]));

export function judge(name, lines, pakBytes, resident) {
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
