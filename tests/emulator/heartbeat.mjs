// Run after launching the starter game.elf or a fixture from cases.mjs.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import {
  EMU_DIR, INSTANCE_FILE, RUN_FILE, isOurEmulator, readJson,
} from '../../tools/emulator/lib.mjs';

const run = readJson(RUN_FILE);
const instance = readJson(INSTANCE_FILE);
assert(run && instance && isOurEmulator(run.pid, instance), 'Launch this worktree’s instance first');
const elf = run.argv[run.argv.indexOf('-elf') + 1];
assert.equal(path.basename(elf).toLowerCase(), 'game.elf');
const mode = process.argv[2] ?? '--starter';
assert(['--starter', '--vu', '--ee', '--near', '--alpha', '--error'].includes(mode));
const ini = fs.readFileSync(path.join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), 'utf8');
assert.match(ini, /^\s*ExtraMemory\s*=\s*false\s*$/mi, 'Expected retail memory setting');

const log = path.join(EMU_DIR, 'pcsx2/logs/emulog.txt');
let previous;
const deadline = Date.now() + 20000;
while (Date.now() < deadline) {
  await delay(250);
  if (!fs.existsSync(log)) continue;
  const text = fs.readFileSync(log, 'utf8');
  const start = text.lastIndexOf('ELF host:' + elf + ' with entry point');
  if (start < 0) continue;
  const current = text.slice(start);
  if (mode === '--error') {
    assert.doesNotMatch(current, /P2E ready/);
    const failure = current.match(/P2E ERROR (.+)/);
    if (!failure) continue;
    assert.match(failure[1], /GAME\.PAK|invalid or corrupt data|unsupported format version/);
    console.log('PASS rejected PAK:', failure[1]);
    process.exit(0);
  }
  assert.doesNotMatch(current, /P2E ERROR/);
  const latest = [...current.matchAll(/P2E heartbeat frame=(\d+) updates=(\d+) dropped=\d+ pad=1 .*?arena=(\d+) heap=(\d+) textures=(\d+) triangles=(\d+) clipped=(\d+) vu=(\d+) sprites=(\d+) frame_us=(\d+)\r?\n/g)].at(-1);
  if (!latest) continue;
  const [frame, updates, arena, heap, textures, triangles, clipped, vu, sprites, us] = latest.slice(1).map(Number);
  assert(arena > 0 && arena <= 256 * 1024 && heap <= 512 * 1024);
  assert(textures > 0 && triangles > 2 && us > 0);
  assert.equal(sprites, mode === '--alpha' ? 3 : 1);
  if (mode === '--near') assert(clipped > 0 && vu === 0);
  if (mode === '--ee') assert(vu === 0 && clipped === 0);
  if (mode === '--vu') assert(vu > 0 && clipped === 0);
  // Require progress during this test. A stale log or paused guest cannot pass.
  if (previous && frame > previous.frame) {
    assert(updates > previous.updates);
    assert.equal(heap, previous.heap);
    assert.equal(readJson(RUN_FILE)?.pid, run.pid);
    assert(isOurEmulator(run.pid, instance));
    console.log('PASS starter scene at frames', previous.frame, 'and', frame, latest[0].trim());
    process.exit(0);
  }
  previous = {frame, updates, heap};
}
throw new Error('No advancing heartbeat with a readable pad in the private emulator log');
