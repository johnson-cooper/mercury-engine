import assert from 'node:assert/strict';
import {join} from 'node:path';
import {execFileSync} from 'node:child_process';
import {decodePng, emulatorArea} from './picture.mjs';
import {prepare, run} from './diagnostics.mjs';

const game = prepare('crash', ['crash_fault.c'], ['p2e_world_update']);
const log = await run(game, 'crash', /P2E CRASH/, 12, true);
const lines = log.match(/P2E CRASH .*/g);
assert.equal(lines.length, 1);
console.log(lines[0]);
assert.match(lines[0], /Mercury Engine - BREAK build=test-crash .*subsystem=update/);
const data = Object.fromEntries([...lines[0].matchAll(/(\w+)=([0-9A-F]{8})/g)].map(m => [m[1], parseInt(m[2], 16)]));
for (const key of 'cause epc bad sr ra sp fp gp a0 a1 a2 a3 scene frame heap arena asset'.split(' '))
  assert(key in data, key);
assert.equal((data.cause >> 2) & 31, 9);
assert(data.frame >= 90 && data.heap > 0 && data.arena > 0 && data.asset < 0xffffffff);
const addr2line = join(process.env.LOCALAPPDATA, 'ps2build/toolchain/ee/bin/mips64r5900el-ps2-elf-addr2line.exe');
const source = execFileSync(addr2line, ['-f', '-e', game.elf, data.epc.toString(16)], {encoding: 'utf8'});
assert.match(source, /crash_fault\.c:\d+/);
const image = decodePng(join(game.root, 'crash.png'));
const [x0, y0, w, h] = emulatorArea(image);
for (let i = 0; i < 7; ++i) {
  let pixels = 0;
  for (let y = 0; y < 16; ++y)
    for (let x = 32; x < 608; ++x) {
      const [r, g, b] = image.pixel(x0 + Math.floor(x * w / 640), y0 + Math.floor((80 + 28 * i + y) * h / 448));
      if (r > 200 && (i ? g > 200 && b > 200 : b < 120)) ++pixels;
    }
  assert(pixels > 100, 'Missing crash screen row ' + i);
}
console.log('PASS crash screen and symbols', source.trim());
