// Play the first-person demo to the lift in this worktree's private PCSX2 instance.
// The instance must be set up and stopped. Run from the repository root.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { copyFileSync, cpSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { EMU_DIR } from '../../tools/emulator/lib.mjs';

const [cook] = process.argv.slice(2);
if (!cook) throw new Error('Usage: node tests/emulator/walkthrough.mjs <p2cook>');
mkdirSync('runtime/ps2/build', {recursive: true});
const root = mkdtempSync('runtime/ps2/build/walk-');
const stage = join(root, 'stage');
mkdirSync(join(stage, 'ps2'), {recursive: true});
cpSync('runtime/common', join(stage, 'common'), {recursive: true});
cpSync('runtime/ps2/ee', join(stage, 'ps2/ee'), {recursive: true});
cpSync('runtime/ps2/iop', join(stage, 'ps2/iop'), {recursive: true});
copyFileSync('tests/emulator/walkthrough.c', join(stage, 'ps2/ee/walkthrough.c'));
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
if (!yaml.includes('ldflags: [')) throw new Error('Update replay linker flags for the current template');
writeFileSync(join(stage, 'ps2.yaml'), yaml.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update", '));
execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, stdio: ['ignore', 2, 2]});

const demo = join(root, 'demo');
execFileSync(cook, ['new', demo, 'Relay Station', 'firstperson'], {stdio: ['ignore', 2, 2]});
execFileSync(cook, ['cook', join(demo, 'project.p2proj'), join(demo, 'GAME.PAK')], {stdio: ['ignore', 2, 2]});
copyFileSync(join(stage, 'build/bin/game.elf'), join(demo, 'game.elf'));

const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {stdio: ['ignore', 'ignore', 2]});
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
instance('launch', '--elf', join(demo, 'game.elf'));
let text = '';
try {
  const deadline = Date.now() + 120000;
  while (Date.now() < deadline && !/P2E walk (finished|stuck)|P2E ERROR/.test(text)) {
    await delay(500);
    try { text = readFileSync(log, 'utf8'); } catch { continue; }
    const start = text.lastIndexOf('walk-'); // this run only
    if (start < 0 || !text.includes(root.split(/[\\/]/).at(-1))) text = '';
  }
} finally {
  instance('stop');
}
const lines = text.split(/\r?\n/).filter(line => /P2E (walk|render|ERROR)/.test(line));
console.log(lines.map(line => line.replace(/^\[[^\]]*\]\s*/, '')).join('\n'));
assert(!/P2E ERROR/.test(text), 'The game reported an error');
const end = text.match(/P2E walk finished frames=(\d+) collected=3 respawns=0 restarts=1/);
assert(end, 'The demo was not finished cleanly');
console.log(`PASS first-person demo finished in ${end[1]} updates: 3 cells, switch, door, lift`);
