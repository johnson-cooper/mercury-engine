import assert from 'node:assert/strict';
import {readFileSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {prepare, rebuild, run} from './diagnostics.mjs';
import {decodePng, emulatorArea} from './picture.mjs';

const game = prepare('recovery', ['recovery.c', 'faults.c'],
  ['read', 'audio_init', 'SifExecModuleBuffer', 'mcWrite', 'p2e_world_update'], ['P2E_GROUP_FAULT']);
const pak = readFileSync(game.pak);
for (const name of ['Save', 'Audio', 'Retry', 'Group', 'Damaged']) {
  const bytes = Buffer.from(pak);
  bytes.write(name[0], 32); // title in the format 5 header
  if (name === 'Damaged') bytes.writeUInt32LE(0, 0);
  writeFileSync(game.pak, bytes);
  const terminal = name === 'Group' || name === 'Damaged';
  const capture = name !== 'Retry';
  const finished = terminal ? /P2E ERROR/ : capture ? /P2E capture warning/ : /P2E heartbeat frame=120 /;
  const text = await run(game, name, finished, 30, capture);
  assert.doesNotMatch(text, /P2E CRASH/);
  if (!terminal) assert.doesNotMatch(text, /P2E ERROR/);
  if (name === 'Save') {
    assert.match(text, /P2E present .* save_us=[1-9]\d* /);
    assert.match(text, /P2E save slot=0 status=1[\s\S]*P2E injected short write bytes=144[\s\S]*P2E save slot=0 status=6[\s\S]*P2E load slot=0 status=1[\s\S]*P2E restored value=10/);
  } else if (name === 'Audio') {
    assert.match(text, /P2E WARNING audio disabled: Cannot start audio service/);
    assert.doesNotMatch(text, /P2E audio |stream_underruns=/);
    assert.match(text, /P2E mem .* iop_free_bytes=[1-9]\d* .*iop_sample_frame=90/);
    assert.match(text, /P2E present .* load_us=[1-9]\d* /);
    assert.match(text, /P2E scene entry=/);
  } else if (name === 'Damaged') {
    assert.match(text, /P2E ERROR GAME.PAK is not a game PAK/);
    assert.doesNotMatch(text, /P2E ready/);
  } else {
    const offsets = [...text.matchAll(/P2E read retry offset=(\d+)/g)].map(m => Number(m[1]));
    assert.equal(offsets.length, 2);
    assert.equal(offsets[0], offsets[1]);
    assert(offsets[0] > pak.readUInt32LE(28));
    assert.match(text, /P2E ready[\s\S]*P2E group release/);
    if (terminal) {
      assert.match(text, /P2E ERROR GAME.PAK read failed after 3 attempts/);
      assert.doesNotMatch(text, /P2E scene entry=/);
    } else {
      assert.match(text, /P2E scene entry=/);
      assert.match(text, /P2E audio .*starts=2 .*underruns=0 read_errors=0/);
    }
  }
  if (!terminal && capture) {
    assert.match(text, /P2E heartbeat frame=120 /);
    const image = decodePng(join(game.root, name + '.png'));
    const [x0, y0, w, h] = emulatorArea(image);
    let pixels = 0;
    for (let y = 44; y < 64; ++y)
      for (let x = 220; x < 420; ++x) {
        const [r, g, b] = image.pixel(x0 + Math.floor(x * w / 640), y0 + Math.floor(y * h / 448));
        if (r > 210 && g > 80 && g < 140 && b < 125) ++pixels;
      }
    assert(pixels > 100, 'No warning visible');
  }
  console.log('PASS', name);
}
pak.write('P', 32);
writeFileSync(game.pak, pak);

// Simulate the last StartThread failing after both workers started. The
// earlier Audio case never actually executes the module's startup code.
const iop = join(game.root, 'ps2/iop/audio.c');
const source = readFileSync(iop, 'utf8');
const failed = source.replace('StartThread(id, NULL) >= 0', '0');
assert.notEqual(failed, source, 'Update the staged RPC startup injection');
writeFileSync(iop, failed);
rebuild(game);
const partial = await run(game, 'Partial', /P2E heartbeat frame=240 /, 30);
assert.match(partial, /P2E WARNING audio disabled: Cannot bind audio service/);
assert.doesNotMatch(partial, /P2E (ERROR|CRASH|audio frame)|R3000A Exception/);
console.log('PASS partial module startup');
