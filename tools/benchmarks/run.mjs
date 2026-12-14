// Run every benchmark scene in this worktree's private PCSX2 instance and record
// what the runtime reports. Run from the repository root with the instance set up
// and stopped:  node tools/benchmarks/run.mjs <p2cook> [--windows N] [--out file.json]
// The numbers are PCSX2's, not a console's.
import { execFileSync } from 'node:child_process';
import assert from 'node:assert/strict';
import { copyFileSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { basename, join, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { EMU_DIR } from '../emulator/lib.mjs';
import { stageRuntime } from '../../tests/emulator/stage.mjs';

const args = process.argv.slice(2);
const option = (name, fallback) => {
  const at = args.indexOf(name);
  return at < 0 ? fallback : args.splice(at, 2)[1];
};
const windows = Number(option('--windows', 8));
const outFile = option('--out', null);
const [cook] = args;
if (!cook || !Number.isSafeInteger(windows) || windows < 1)
  throw new Error('Usage: node tools/benchmarks/run.mjs <p2cook> [--windows N] [--out file.json]');

const instance = (...words) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...words], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const ini = readFileSync(join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), 'utf8');
assert.match(ini, /^ExtraMemory\s*=\s*false\s*$/mi);
assert.match(ini, /^EECycleRate\s*=\s*0\s*$/mi);
assert.match(ini, /^EECycleSkip\s*=\s*0\s*$/mi);

mkdirSync('runtime/ps2/build', {recursive: true});
const root = mkdtempSync('runtime/ps2/build/bench-');
const stage = join(root, 'stage');
stageRuntime(stage);
copyFileSync('runtime/ps2/staged.yaml', join(stage, 'ps2.yaml'));
execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, stdio: ['ignore', 2, 2]});

const project = join(root, 'project');
execFileSync(resolve(cook), ['new', project, 'Benchmarks', 'benchmark'], {stdio: ['ignore', 2, 2]});
const scenes = readdirSync(join(project, 'scenes')).filter(f => /^\d\d_.*\.p2scene$/.test(f)).sort();

const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const fields = line => Object.fromEntries([...line.matchAll(/(\w+)=(\d+)(?=\s|$)/g)].map(m => [m[1], Number(m[2])]));
const median = values => values.sort((a, b) => a - b)[Math.floor(values.length / 2)];

const results = [];
for (const file of scenes) {
  const name = file.replace('.p2scene', '');
  const out = join(root, name);
  mkdirSync(out);
  execFileSync(resolve(cook), ['cook', join(project, 'project.p2proj'), join(out, 'GAME.PAK'), `scenes/${file}`],
    {stdio: ['ignore', 'ignore', 2]});
  copyFileSync(join(stage, 'build/bin/game.elf'), join(out, 'game.elf'));

  const marker = `${basename(root)}/${name}/game.elf`;
  let samples = [];
  let failure = null;
  instance('launch', '--elf', join(out, 'game.elf'));
  try {
    const deadline = Date.now() + 30000 + windows * 4000;
    while (Date.now() < deadline && samples.length <= windows && !failure) {
      await delay(500);
      let text;
      try { text = readFileSync(log, 'utf8'); } catch { continue; }
      if (!text.replaceAll('\\', '/').includes(marker)) continue; // still the previous run's log
      failure = text.match(/P2E (?:ERROR|CRASH) (.+)/)?.[1].trim() ?? null;
      samples = [...text.matchAll(/P2E perf (v=1 [^\r\n]*)\r?\n/g)].map(m => fields(m[1]));
    }
  } finally {
    instance('stop');
  }
  if (failure) throw new Error(`${name}: ${failure}`);
  if (samples.length <= windows) throw new Error(`${name}: only ${samples.length} measurement windows arrived`);
  samples = samples.slice(1, windows + 1); // the first second includes start-up
  for (const [i, sample] of samples.entries()) {
    assert.equal(sample.frames, 60, name);
    assert.equal(sample.frame, 60 * (i + 2), name);
  }
  const summary = {scene: name, windows: samples.length};
  for (const key of Object.keys(samples[0])) {
    if (['v', 'frame', 'scene', 'frames'].includes(key)) continue;
    const values = samples.map(s => s[key]).filter(v => v !== undefined);
    assert.equal(values.length, windows, name + ' incomplete ' + key);
    summary[key] = key === 'late' ? values.reduce((a, b) => a + b, 0)
      : key.endsWith('max_us') ? Math.max(...values) : median(values);
  }
  results.push(summary);
  console.error(`${name}: frame ${summary.frame_avg_us} us, work ${summary.work_avg_us} us`);
}

const columns = [
  ['Scene', r => r.scene], ['FPS', r => (1e6 / r.frame_avg_us).toFixed(1)], ['Late', r => r.late],
  ['Work avg ms', r => (r.work_avg_us / 1000).toFixed(2)], ['Work max ms', r => (r.work_max_us / 1000).toFixed(2)],
  ['Update ms', r => (r.update_us / 1000).toFixed(2)], ['Submit ms', r => (r.submit_us / 1000).toFixed(2)],
  ['GS wait ms', r => (r.gs_wait_us / 1000).toFixed(2)], ['Triangles drawn', r => r.tris], ['Binds', r => r.binds],
  ['Texture KiB', r => Math.round((r.tex_bytes + (r.clut_bytes ?? 0)) / 1024)],
];
console.log(`| ${columns.map(c => c[0]).join(' | ')} |`);
console.log(`|${columns.map(() => '---').join('|')}|`);
for (const r of results) console.log(`| ${columns.map(c => c[1](r)).join(' | ')} |`);
if (outFile) writeFileSync(outFile, JSON.stringify({measuredIn: 'PCSX2', windows, results}, null, 2) + '\n');
