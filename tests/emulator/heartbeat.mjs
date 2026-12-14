// Run after launching heartbeat.elf with pcsx2-instance.mjs. No input injection.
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
assert.equal(path.basename(elf), 'heartbeat.elf');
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
  assert.doesNotMatch(current, /PS2 .*failed|PS2 pad unavailable/);
  const latest = [...current.matchAll(/PS2 heartbeat frame=(\d+) pad=1 cross=[01]\r?\n/g)].at(-1);
  if (!latest) continue;
  const frame = Number(latest[1]);
  // Require progress during this test. A stale log or paused guest cannot pass.
  if (frame > previous) {
    assert.equal(readJson(RUN_FILE)?.pid, run.pid);
    assert(isOurEmulator(run.pid, instance));
    console.log('PASS heartbeat with pad reads at frames', previous, 'and', frame);
    process.exit(0);
  }
  previous = frame;
}
throw new Error('No advancing heartbeat with a readable pad in the private emulator log');
