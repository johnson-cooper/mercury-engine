// Build the EE Ethernet diagnostic and run it in private PCSX2 or serve a retail PS2.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import {createSocket} from 'node:dgram';
import {once} from 'node:events';
import {cpSync, mkdirSync, readFileSync, writeFileSync} from 'node:fs';
import {networkInterfaces} from 'node:os';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {setIni} from './card.mjs';
import {run} from './diagnostics.mjs';

const args = process.argv.slice(2);
const retail = args[0] === '--retail';
if (retail) args.shift();
const [address, out = 'runtime/ps2/build/m013-probe'] = args;
const local = Object.values(networkInterfaces()).flat().find(item => item.address === address);
assert(local?.family === 'IPv4' && !local.internal,
       'Usage: node tests/emulator/netprobe.mjs [--retail] <host LAN IPv4 address> [new-output-dir]');
assert(/^(?:10\.|192\.168\.|172\.(?:1[6-9]|2\d|3[01])\.)/.test(address), 'Supply a private LAN address');
const packed = address.split('.').reduce((n, octet) => (n * 256 + Number(octet)), 0);
const root = resolve(out);
const temp = resolve('build/tmp');
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini');
let original;
if (!retail) {
  const status = JSON.parse(execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', 'status']));
  assert.equal(status.running, false, 'The private emulator must be stopped');
  original = readFileSync(ini);
  assert.match(original.toString('utf8'), /^EthApi\s*=\s*Sockets\s*$/mi, 'Configure Sockets on the private instance');
}
mkdirSync(root);
mkdirSync(temp, {recursive: true});
for (const path of ['netprobe', 'ee', 'iop/probe'])
  cpSync(join('runtime/ps2', path), join(root, path), {recursive: true});

const listener = createSocket('udp4');
try {
  listener.bind(0, address);
  await once(listener, 'listening');
  let replies = 0;
  const lengths = new Set();
  listener.on('message', (bytes, peer) => {
    if (replies >= 6 || (bytes.length !== 32 && bytes.length !== 1200) ||
        bytes.toString('ascii', 0, 4) !== 'M013' || bytes[4] > 2) return;
    for (let i = 5; i < bytes.length; i++) if (bytes[i] !== ((i + bytes[4]) & 255)) return;
    replies++;
    listener.send(bytes, peer.port, peer.address, error => {
      if (!error) lengths.add(bytes.length);
    });
  });

  const port = listener.address().port;
  const config = readFileSync('runtime/ps2/netprobe.yaml', 'utf8');
  const flag = 'P2E_NET_DIAGNOSTIC=1';
  assert(config.includes(flag));
  writeFileSync(join(root, 'netprobe.yaml'),
    config.replace(flag, `${flag}, P2E_NET_SERVER_IP=0x${packed.toString(16)}u, P2E_NET_SERVER_PORT=${port}`));
  const result = spawnSync('ps2build', ['build', '-c', 'netprobe.yaml', '--toolchain', 'gcc'],
    {cwd: root, env: {...process.env, TEMP: temp, TMP: temp}, encoding: 'utf8', timeout: 120_000});
  const buildLog = (result.stdout ?? '') + (result.stderr ?? '');
  writeFileSync(join(root, 'build.log'), buildLog);
  if (result.error) throw result.error;
  assert.equal(result.status, 0, buildLog);
  assert.doesNotMatch(buildLog, /\b(?:warning|error):/i);
  const elf = name => join(root, 'build/bin', `${name}.elf`);
  if (retail) {
    const names = ['netprobe-base', 'netprobe'];
    writeFileSync(join(root, 'SHA256SUMS.txt'), names.map(name =>
      `${createHash('sha256').update(readFileSync(elf(name))).digest('hex')}  build/bin/${name}.elf\n`).join(''));
    console.log(`Listening on ${address}:${port} for up to 5 minutes. Boot ${elf('netprobe')} on the PS2.`);
    const until = Date.now() + 300_000;
    while (lengths.size < 2 && Date.now() < until) await delay(100);
    assert.deepEqual(lengths, new Set([32, 1200]));
    console.log('Host sent both replies. Check the console screen for exchange and summary PASS.');
  } else {
    const done = /P2E netprobe step=summary result=(?:PASS|FAIL)/;
    const base = await run({elf: elf('netprobe-base'), root}, 'control', done, 15);
    assert.match(base, /P2E netprobe step=summary result=PASS/);
    let sockets = setIni(original.toString('utf8'), 'DEV9/Eth', 'EthEnable', 'true');
    sockets = setIni(sockets, 'DEV9/Eth', 'InterceptDHCP', 'true');
    writeFileSync(ini, sockets);
    const probe = await run({elf: elf('netprobe'), root}, 'ethernet', done, 50);
    assert.match(probe, /P2E netprobe step=summary result=PASS/);
    assert.match(probe, /P2E netprobe step=echo result=PASS bytes=32\b/);
    assert.match(probe, /P2E netprobe step=echo result=PASS bytes=1200\b/);
    assert.deepEqual(lengths, new Set([32, 1200]));
    console.log('PASS private PCSX2 UDP echo for 32 and 1200 bytes');
  }
} finally {
  if (original) writeFileSync(ini, original);
  try { listener.close(); } catch (error) {
    if (error.code !== 'ERR_SOCKET_DGRAM_NOT_RUNNING') throw error;
  }
}
