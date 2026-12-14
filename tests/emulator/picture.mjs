import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import zlib from 'node:zlib';
import { EMU_DIR, RUN_FILE, readJson } from '../../tools/emulator/lib.mjs';

export function decodePng(file) {
  const data = readFileSync(file);
  let at = 8, width, height, channels, idat = [];
  while (at < data.length) {
    const length = data.readUInt32BE(at), type = data.toString('latin1', at + 4, at + 8);
    const body = data.subarray(at + 8, at + 8 + length);
    if (type === 'IHDR') {
      width = body.readUInt32BE(0);
      height = body.readUInt32BE(4);
      assert(body[8] === 8 && (body[9] === 2 || body[9] === 6) && body[12] === 0, 'Unsupported PNG');
      channels = body[9] === 6 ? 4 : 3;
    } else if (type === 'IDAT') idat.push(body);
    at += 12 + length;
  }
  const raw = zlib.inflateSync(Buffer.concat(idat)), stride = width * channels;
  const out = Buffer.alloc(stride * height);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (stride + 1)];
    for (let x = 0; x < stride; x++) {
      const a = x >= channels ? out[y * stride + x - channels] : 0;
      const b = y ? out[(y - 1) * stride + x] : 0;
      const c = y && x >= channels ? out[(y - 1) * stride + x - channels] : 0;
      let p = 0;
      if (filter === 1) p = a;
      else if (filter === 2) p = b;
      else if (filter === 3) p = (a + b) >> 1;
      else if (filter === 4) {
        const e = a + b - c, pa = Math.abs(e - a), pb = Math.abs(e - b), pc = Math.abs(e - c);
        p = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
      }
      out[y * stride + x] = (raw[y * (stride + 1) + 1 + x] + p) & 255;
    }
  }
  const pixel = (x, y) => {
    const i = y * stride + x * channels;
    return [out[i], out[i + 1], out[i + 2]];
  };
  return {width, height, pixel};
}

export const same = (a, b) => a[0] === b[0] && a[1] === b[1] && a[2] === b[2];

// PCSX2 pillarboxes the picture in pure black between its menu and status bars.
export function emulatorArea(image) {
  const middle = image.height >> 1, black = [0, 0, 0];
  let x0 = 0, x1 = image.width - 1;
  while (x0 < x1 && same(image.pixel(x0, middle), black)) x0++;
  while (x1 > x0 && same(image.pixel(x1, middle), black)) x1--;
  assert(x0 > 8, 'Expected black bars beside the picture');
  // Start-up messages can cover one bar, so take the taller reading of the two.
  let y0 = middle, y1 = middle;
  for (const column of [x0 - 4, x1 + 4]) {
    let top = middle, bottom = middle;
    while (top > 0 && same(image.pixel(column, top - 1), black)) top--;
    while (bottom < image.height - 1 && same(image.pixel(column, bottom + 1), black)) bottom++;
    y0 = Math.min(y0, top);
    y1 = Math.max(y1, bottom);
  }
  return [x0, y0, x1 - x0 + 1, y1 - y0 + 1];
}

const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {stdio: ['ignore', 'ignore', 2]});
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');

export async function capture(directory, image) {
  rmSync(log, {force: true});
  instance('launch', '--elf', join(directory, 'game.elf'));
  try {
    const deadline = Date.now() + 30000;
    let line;
    while (!line && Date.now() < deadline) {
      await delay(250);
      if (!existsSync(log)) continue;
      const text = readFileSync(log, 'utf8');
      assert.doesNotMatch(text, /P2E ERROR/);
      line = [...text.matchAll(/P2E render frame=(\d+) .*/g)].find(m => Number(m[1]) >= 120)?.[0];
    }
    assert(line, 'No render line within 30 s');
    execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'tests/emulator/capture.ps1',
      '-ProcessId', String(readJson(RUN_FILE).pid), '-Out', image], {stdio: ['ignore', 2, 2]});
    return {render: line.trim(), log: readFileSync(log, 'utf8')};
  } finally {
    instance('stop');
  }
}
