import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { mkdirSync, mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const check = process.argv[2] === '--check';
const [server, client, fixture, output, pad = '1'] = process.argv.slice(check ? 3 : 2);
if (!output) {
  console.error('usage: node desktop-demo.mjs [--check] SERVER DESKTOP FIXTURE OUTPUT_DIR [PAD_INDEX]');
  process.exit(2);
}

mkdirSync(output, { recursive: true });
const dir = mkdtempSync(join(resolve(output), 'run-'));
console.log('Netplay files in', dir);
const pak = join(dir, 'GAME.PAK');
const port = join(dir, 'port');
const active = new Set();

function stop() {
  for (const child of active) child.kill();
}
process.once('SIGINT', stop);
process.once('SIGTERM', stop);

function run(program, args) {
  const child = spawn(resolve(program), args, { stdio: 'inherit' });
  active.add(child);
  return new Promise((success, failure) => {
    child.once('error', failure);
    child.once('close', (code, signal) => {
      active.delete(child);
      if (code === 0) success();
      else failure(new Error(program + ' exited with ' + (code ?? signal)));
    });
  });
}

function actorsInScreenshot(path, actors) {
  const bmp = readFileSync(path);
  assert.equal(bmp.toString('ascii', 0, 2), 'BM');
  const offset = bmp.readUInt32LE(10);
  const w = bmp.readInt32LE(18);
  const h = bmp.readInt32LE(22);
  const bytes = bmp.readUInt16LE(28) / 8;
  assert.equal(w, 640);
  assert.equal(h, 448);
  assert.ok(bytes === 3 || bytes === 4);
  const stride = Math.ceil(w * bytes / 4) * 4;

  for (const [slot, match] of actors.entries()) {
    const x = Math.floor(Number(match[1]) / 256);
    const y = Math.floor(Number(match[2]) / 256);
    assert.ok(x > 10 && x < w - 10 && y > 10 && y < h - 10);
    // The robot's body is orange (slot 0), or green-tinted (slot 1).
    // Sample its interior, away from the visor and bilinear sprite edges.
    const rgb = slot === 0 ? [236, 130, 60] : [59, 130, 30];
    let count = 0;
    for (let dy = 2; dy <= 5; ++dy) {
      for (let dx = -2; dx <= 2; ++dx) {
        const at = offset + (h - 1 - y - dy) * stride + (x + dx) * bytes;
        if (rgb.every((v, channel) => Math.abs(v - bmp[at + 2 - channel]) <= 8)) ++count;
      }
    }
    assert.ok(count >= 10, path + ' lacks the slot ' + slot + ' robot at ' + x + ',' + y);
  }
}

let timer;
try {
  if (check) timer = setTimeout(stop, 30_000);
  await run(fixture, ['--pak', pak]);
  const common = ['--pak', pak, '--actor', '12345678abcdef01', '--actor', '12345678abcdef02',
    '--address', '127.0.0.1', '--port-file', port];
  const serverArgs = [...common, '--port', '0'];
  if (check) {
    const script = join(dir, 'right.txt');
    writeFileSync(script, '25 0x0020\n');
    const serverResult = join(dir, 'server.txt');
    await Promise.all([
      run(server, [...serverArgs, '--ticks', '180', '--result', serverResult]),
      ...[0, 1].map(i => run(client, [...common, '--script', script, '--ticks', '180',
        '--frames', '900', '--result', join(dir, 'client' + i + '.txt'),
        '--screenshot', join(dir, 'client' + i + '.bmp')])),
    ]);
    const state = path => readFileSync(path, 'utf8').replaceAll('\r', '')
      .split('\n').filter(line => /^(final|actor) /.test(line)).join('\n');
    const canonical = state(serverResult);
    assert.match(canonical, /^final tick 180\n/);
    const actors = [...canonical.matchAll(/^actor [01] [0-9a-f]+ x (-?\d+) y (-?\d+)$/gm)];
    assert.equal(actors.length, 2);
    assert.notEqual(Number(actors[0][1]), 80 * 256, 'first actor never moved');
    assert.notEqual(Number(actors[1][1]), 160 * 256, 'second actor never moved');
    for (const i of [0, 1]) {
      assert.equal(state(join(dir, 'client' + i + '.txt')), canonical);
      actorsInScreenshot(join(dir, 'client' + i + '.bmp'), actors);
    }
    console.log('Both captures show the authoritative positions.\n' + canonical);
  } else {
    // Keep the server alive until both players close their windows.
    const serverDone = run(server, serverArgs);
    await Promise.race([serverDone, Promise.all([
      run(client, common),
      run(client, [...common, '--pad', pad]),
    ])]);
  }
} finally {
  clearTimeout(timer);
  stop();
}
