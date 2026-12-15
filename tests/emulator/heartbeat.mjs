// Run after launching the starter game.elf or a fixture from cases.mjs or platformer.mjs.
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
const replay = mode === '--roundtrip' || mode === '--restart';
const pure2D = replay || mode === '--platformer' || mode === '--dense';
assert(pure2D || ['--transforms', '--starter', '--vu', '--ee', '--near', '--alpha', '--rotate', '--error'].includes(mode));
const ini = fs.readFileSync(path.join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), 'utf8');
assert.match(ini, /^\s*ExtraMemory\s*=\s*false\s*$/mi, 'Expected retail memory setting');

const log = path.join(EMU_DIR, 'pcsx2/logs/emulog.txt');
let previous;
const deadline = Date.now() + (replay ? 60000 : 20000);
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
  const draw = [...current.matchAll(/P2E draw frame=(\d+) scene=(\d+) collected=(\d+)\/(\d+) batches=(\d+) binds=(\d+) gif_qw=(\d+) update_us=(\d+) submit_us=(\d+) gs_wait_us=(\d+) vsync_us=(\d+)/g)]
    .find(m => Number(m[1]) === frame);
  assert(draw, 'Missing draw counters for heartbeat');
  const [, scene, collected, total, batches, binds, qw, update, submit, gs, sync] = draw.slice(1).map(Number);
  assert(textures > 0 && batches > 0 && binds > 0 && qw > 0 && submit > 0);
  assert(us >= update + submit + gs + sync && us - update - submit - gs - sync <= 3);
  if (pure2D) {
    assert(triangles === 0 && clipped === 0 && vu === 0);
    assert(sprites > 0 && sprites <= batches * 64 && binds <= batches);
  } else if (mode === '--transforms') {
    // 2 rotated sheets and 3 rotated flags take the triangle path; the flags cross edges.
    assert(vu === 0 && triangles === 10 && clipped === 3 && sprites > 11);
  } else {
    assert(triangles > 2);
    assert.equal(sprites, mode === '--alpha' || mode === '--rotate' ? 3 : 1);
  }
  if (mode === '--platformer') {
    assert.equal(total, 10);
    assert.equal(sprites, 66);
    assert(batches === 5 && binds === 4 && qw < 200);
  }
  if (mode === '--dense') assert(sprites === 4480 && batches === 70 && binds === 1 && qw > 8192);
  if (mode === '--rotate') assert(clipped > 0 && vu > 0 && batches === 2 && binds === 2);
  if (mode === '--near') assert(clipped > 0 && vu > 0); // VU1 clips the near plane itself
  if (mode === '--ee') assert(vu === 0 && clipped === 0);
  if (mode === '--vu') assert(vu > 0 && clipped === 0);
  // Require progress during this test. A stale log or paused guest cannot pass.
  if (previous && frame > previous.frame) {
    assert(updates > previous.updates);
    assert.equal(heap, previous.heap);
    if (replay) {
      const goals = [...current.matchAll(/P2E replay from=(\d+) to=(\d+) steps=(\d+) collected=(\d+)/g)];
      const loads = [...current.matchAll(/P2E scene entry=(\d+) frame=(\d+) collected=(\d+)\/(\d+) arena=(\d+) heap=(\d+)/g)];
      if (loads.length < 2 || frame <= Number(loads[1][2])) continue;
      for (let i = 0; i < 2; ++i) {
        const [from, to, steps, coins] = goals[i].slice(1).map(Number);
        const [entry, , taken, available, used, allocated] = loads[i].slice(1).map(Number);
        assert.equal(to, entry);
        assert.equal(from === to, mode === '--restart');
        assert(steps === 571 && coins > 0 && taken === 0);
        assert.equal(available, i === 0 && mode === '--roundtrip' ? 9 : 10);
        assert(used > 0 && used <= arena && allocated === heap);
        console.log(goals[i][0], loads[i][0]);
      }
      assert.equal(goals[0][2], goals[1][1]);
      assert.equal(goals[0][1], goals[1][2]);
      assert(scene === Number(goals[0][1]) && collected === 0 && total === 10);
    }
    if (mode === '--starter') {
      assert.match(current, /P2E mem .* iop_free_bytes=[1-9]\d* .*iop_largest_bytes=[1-9]\d* iop_sample_frame=[1-9]/);
      assert.match(current, /P2E present .* vif_wait_us=[1-9]\d* /);
    }
    assert.equal(readJson(RUN_FILE)?.pid, run.pid);
    assert(isOurEmulator(run.pid, instance));
    console.log('PASS', mode, 'frames', previous.frame, 'and', frame, draw[0], latest[0].trim());
    process.exit(0);
  }
  previous = {frame, updates, heap};
}
throw new Error('No advancing heartbeat with a readable pad in the private emulator log');
