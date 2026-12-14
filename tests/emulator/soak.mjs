import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {prepare, run} from './diagnostics.mjs';
import {fields} from './streams.mjs';

const cycles = Number(process.argv[3] ?? 60), idle = Number(process.argv[4] ?? 300);
assert(Number.isInteger(cycles) && cycles >= 8 && cycles <= 10000);
assert(Number.isInteger(idle) && idle >= 18 && idle <= 86400);
const done = /P2E soak done[\s\S]*P2E perf [\s\S]*P2E mem /;
async function measure() {
  const game = prepare('soak', ['soak.c'], ['p2e_world_update', 'CreateSema', 'DeleteSema'],
    ['SOAK_CYCLES=' + cycles, 'SOAK_IDLE=' + idle]);
  return run(game, 'soak', done, 40 + 5 * cycles + idle * 2);
}
const log = process.argv[2] === '--log' ? readFileSync(process.argv[5], 'utf8') : await measure();
assert.match(log, done);
assert.doesNotMatch(log, /P2E (CRASH|ERROR|read retry|card service unavailable)/);
const all = prefix => log.split(/\r?\n/).filter(l => l.includes('P2E ' + prefix)).map(fields);
const scenes = all('scene '), saves = all('save '), audio = all('audio '), mem = all('mem ');
const semas = all('soak updates='), perf = all('perf '), beats = all('heartbeat ');
const same = (values, label) => {
  assert(values.length && Number.isFinite(values[0]), label);
  assert.equal(new Set(values).size, 1, label + ' ' + [...new Set(values)]);
  return values[0];
};
console.log(scenes.length, 'transitions', saves.length, 'saves', perf.length, 'windows', audio.at(-1), semas.at(-1));
assert.equal(scenes.length, 6 * cycles);
assert.equal(all('group load').length, 5 * cycles + 1);
assert.equal(all('group release').length, 5 * cycles);
assert.equal(saves.length, Math.ceil(cycles / 4));
assert.equal(same(saves.map(s => s.status), 'save status'), 1);
assert.equal(new Set(scenes.map(s => s.entry)).size, 5);
for (const entry of new Set(scenes.map(s => s.entry))) {
  const group = scenes.filter(s => s.entry === entry);
  same(group.map(s => s.arena), 'arena ' + entry);
}
assert.equal(scenes.filter((s, i) => s.entry === scenes[i - 1]?.entry).length, cycles);
assert(perf.length >= idle + cycles * 1.5 - 3);
assert(audio.length >= perf.length - 2 && mem.length >= perf.length && semas.length >= cycles + idle / 1.5);
assert.equal(same(beats.map(s => s.dropped), 'dropped'), 0);
assert.equal(same(perf.map(s => s.late), 'late'), 0);
assert.equal(same(audio.map(s => s.underruns), 'underruns'), 0);
assert.equal(same(audio.map(s => s.read_errors), 'read errors'), 0);
const end = audio.at(-1);
assert.equal(end.starts, 2 * cycles + 1);
assert.equal(end.opens, end.starts);
assert.equal(end.closes, end.opens - 1);
assert(end.loops >= Math.floor(idle / 14));
for (const a of audio) assert([0, 1].includes(a.opens - a.closes));
const idleAudio = log.split('P2E soak idle')[1].split(/\r?\n/).filter(l => l.includes('P2E audio ')).map(fields);
assert(idleAudio.length >= idle - 1);
assert(idleAudio.at(-1).frame - idleAudio[0].frame >= 60 * (idle - 2));
assert(idleAudio.at(-1).played - idleAudio[0].played > (idle - 2) * 24000);
const heap = same(mem.map(m => m.heap_high), 'heap high');
same(mem.map(m => m.heap), 'heap');
same(mem.map(m => m.arena), 'largest arena');
const free = same(audio.map(a => a.iop_free), 'IOP free');
const live = same(semas.map(s => s.created - s.deleted), 'EE semaphores');
assert(semas.at(-1).created > semas[0].created && live > 0 && free > 0);
console.log('PASS soak', {cycles, idle, heap, free, live, frames: beats.at(-1).frame});
