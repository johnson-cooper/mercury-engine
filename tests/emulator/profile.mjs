// Usage: node tests/emulator/profile.mjs <cooked platformer directory>
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';

const project = process.argv[2];
assert(project && existsSync(join(project, 'GAME.PAK')), 'Provide a cooked platformer directory');
const root = resolve(mkdtempSync('runtime/ps2/build/profile-'));
console.log(root);
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {stdio: ['ignore', 'ignore', 2]});
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const flags = ['padGetState', 'padRead', 'renderer_frame'].map(name => '"-Wl,--wrap=' + name + '", ').join('');
const template = readFileSync('runtime/ps2/staged.yaml', 'utf8').replace('ldflags: [', 'ldflags: [' + flags);
const costs = [];
for (const enabled of [1, 0]) {
  const dir = join(root, enabled ? 'on' : 'off');
  mkdirSync(join(dir, 'ps2'), {recursive: true});
  cpSync('runtime/common', join(dir, 'common'), {recursive: true});
  for (const sub of ['ee', 'iop']) cpSync('runtime/ps2/' + sub, join(dir, 'ps2', sub), {recursive: true});
  copyFileSync('tests/emulator/profile.c', join(dir, 'ps2/ee/probe.c'));
  writeFileSync(join(dir, 'ps2.yaml'), template.replace('debug: true', 'debug: true\n    defines: [P2E_PROFILE=' + enabled + ']'));
  execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: dir, stdio: ['ignore', 2, 2]});
  const bin = join(dir, 'build/bin'), elf = join(bin, 'game.elf'), file = join(bin, 'P2EPERF.TXT');
  copyFileSync(join(project, 'GAME.PAK'), join(bin, 'GAME.PAK'));
  if (!enabled) assert(!readFileSync(elf).includes('P2EPERF.TXT'));
  let text = '';
  instance('launch', '--elf', elf);
  try {
    const deadline = Date.now() + 45000;
    while (Date.now() < deadline) {
      await delay(250);
      if (!existsSync(log)) continue;
      const data = readFileSync(log, 'utf8');
      const start = data.lastIndexOf('ELF host:' + elf + ' with entry point');
      if (start < 0) continue;
      text = data.slice(start);
      if (/P2E heartbeat frame=540 |P2E ERROR/.test(text)) break;
    }
    writeFileSync(join(dir, 'run.log'), text);
  } finally { instance('stop'); }
  assert(!text.includes('P2E ERROR') && text.includes('P2E heartbeat frame=540 '), 'Boot/heartbeat failed');
  const cost = Number(text.match(/P2E cost frames=300 work_ns=(\d+)/)[1]);
  costs.push(cost);
  console.log('profile', enabled, 'work_ns', cost);
  const records = text.match(/P2E perf .+/g) ?? [];
  assert(text.includes('P2E mem '));
  if (!enabled) {
    assert(!existsSync(file) && !records.length && !text.includes('P2E profile save'));
    continue;
  }
  assert.deepEqual(text.match(/P2E profile save=\w+/g), ['P2E profile save=ok', 'P2E profile save=ok']);
  const saved = readFileSync(file, 'utf8').trim().split(/\r?\n/);
  const before = text.slice(0, text.lastIndexOf('P2E profile save'));
  assert.deepEqual(saved, [before.match(/P2E build .+/)[0], before.match(/P2E ready .+/)[0],
    before.match(/P2E mem .+/g).at(-1), ...before.match(/P2E perf .+/g)]);
  assert(records.length >= 8);
  console.log(saved[0], saved[1], saved[2], saved.at(-1));
  const fields = 'v frame scene frames late frame_avg_us frame_max_us work_avg_us work_p50_us work_p95_us work_p99_us work_max_us update_us audio_us submit_us gs_wait_us vsync_us tris clipped culled batches binds sprites gif_qw chain_qw tex_upload_bytes tex_bytes clut_bytes iop_free_bytes';
  records.forEach((record, i) => {
    const p = Object.fromEntries([...record.matchAll(/(\w+)=(\d+)/g)].map(([, k, v]) => [k, Number(v)]));
    for (const key of fields.split(' ')) assert(key in p, key);
    assert(p.v === 1 && p.frames === 60 && p.frame === (i + 1) * 60 + Number(i >= 6) + Number(i >= 7));
    assert(p.work_p50_us <= p.work_p95_us && p.work_p95_us <= p.work_p99_us && p.work_p99_us === p.work_max_us);
    assert(p.work_avg_us <= p.work_max_us && p.frame_avg_us <= p.frame_max_us);
    assert(p.sprites === 66 && p.batches === 5 && p.binds === 4 && p.tex_upload_bytes === 0);
    assert(p.iop_free_bytes > 0 && p.iop_free_bytes < 2097152);
  });
}
console.log('PASS profile save, 300-frame mean work delta (ns)', costs[0] - costs[1]);
