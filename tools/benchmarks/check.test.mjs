// Exercise the comparator without booting the emulator or editing its baseline.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {test} from 'node:test';
import {fileURLToPath} from 'node:url';

const baseline = readFileSync(new URL('./baseline.json', import.meta.url), 'utf8');
const check = fileURLToPath(new URL('./check.mjs', import.meta.url));
for (const [name, status, change] of [
  ['unchanged', 0, () => {}],
  ['within tolerance', 0, rows => { rows[0].work_avg_us += 15; }],
  ['mean work', 1, rows => { rows[0].work_avg_us *= 2; }],
  ['p95 work', 1, rows => { rows[3].work_p95_us *= 2; }],
  ['counter', 1, rows => { ++rows[5].gif_qw; }],
  ['late frames', 1, rows => { ++rows[2].late; }],
  ['missing scene', 2, rows => { rows.pop(); }],
  ['duplicate scene', 2, rows => { rows.push(rows[0]); }],
  ['missing measurement', 2, rows => { delete rows[0].work_avg_us; }],
]) {
  test(name, t => {
    const dir = mkdtempSync(join(tmpdir(), 'mercury-bench-'));
    t.after(() => rmSync(dir, {recursive: true, force: true}));
    const run = JSON.parse(baseline);
    change(run.results);
    const file = join(dir, 'run.json');
    writeFileSync(file, JSON.stringify(run));
    const result = spawnSync(process.execPath, [check, file], {encoding: 'utf8'});
    assert.equal(result.status, status, result.stderr + result.stdout);
  });
}
