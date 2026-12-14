// Compare a fresh run.mjs --out file with the reviewed PCSX2 baseline.
// 0 = pass, 1 = regression, 2 = malformed or incomparable result.
import {readFileSync} from 'node:fs';

const counters = [
  'tris', 'clipped', 'culled', 'batches', 'binds', 'sprites', 'gif_qw',
  'chain_qw', 'tex_upload_bytes', 'tex_bytes', 'clut_bytes'
];
const timings = ['work_avg_us', 'work_p95_us'];

function load(file) {
  const run = JSON.parse(readFileSync(file, 'utf8'));
  if (run.measuredIn !== 'PCSX2' || !Number.isSafeInteger(run.windows) || run.windows < 1 ||
      !Array.isArray(run.results) || !run.results.length)
    throw new Error('Expected a PCSX2 benchmark JSON from run.mjs');
  const scenes = new Map();
  for (const row of run.results) {
    if (typeof row.scene !== 'string' || !row.scene || scenes.has(row.scene) || row.windows !== run.windows)
      throw new Error('Missing or duplicate scene, or wrong window count for ' + row.scene);
    for (const key of [...timings, ...counters, 'late']) {
      if (!Number.isSafeInteger(row[key]) || row[key] < 0 || (timings.includes(key) && !row[key]))
        throw new Error(row.scene + ' missing or invalid ' + key);
    }
    scenes.set(row.scene, row);
  }
  return {scenes, windows: run.windows};
}

function check() {
  if (process.argv.length !== 3) throw new Error('Usage: node tools/benchmarks/check.mjs <run.json>');
  const baseline = load(new URL('./baseline.json', import.meta.url));
  const current = load(process.argv[2]);
  if (current.windows !== baseline.windows)
    throw new Error('Run with --windows ' + baseline.windows);
  for (const name of new Set([...baseline.scenes.keys(), ...current.scenes.keys()]))
    if (!baseline.scenes.has(name) || !current.scenes.has(name))
      throw new Error('Scene list changed at ' + name + '. Review the benchmark before replacing the baseline.');
  let failures = 0;
  for (const [name, before] of baseline.scenes) {
    const after = current.scenes.get(name);
    for (const key of [...timings, ...counters, 'late']) {
      const limit = before[key] + (timings.includes(key) ? Math.max(15, Math.floor(before[key] * 0.05)) : 0);
      if (after[key] > limit) {
        ++failures;
        console.error(name, key, before[key], '->', after[key], 'limit', limit);
      }
    }
  }
  console.log(failures ? 'FAIL' : 'PASS', baseline.scenes.size, 'PCSX2 scenes,', failures, 'regressions');
  return failures ? 1 : 0;
}

try {
  process.exitCode = check();
} catch (error) {
  console.error(error.message);
  process.exitCode = 2;
}
