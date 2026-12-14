// Drives tools/emulator/mcp-proxy.mjs over stdio. Asks for the default ports on
// purpose: the proxy must replace them with this worktree's ports.
// Usage: node tests/emulator/proxy_smoke.mjs   (launch the instance first)
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { INSTANCE_FILE, readJson } from '../../tools/emulator/lib.mjs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const proxy = path.join(path.dirname(fileURLToPath(import.meta.url)), '../../tools/emulator/mcp-proxy.mjs');
const child = spawn(process.execPath, [proxy], { stdio: ['pipe', 'pipe', 'inherit'] });
const waiting = new Map();
createInterface({ input: child.stdout }).on('line', (l) => {
  const m = JSON.parse(l);
  waiting.get(m.id)?.(m);
});
let id = 0;
const send = (method, params) => new Promise((resolve, reject) => {
  const n = ++id;
  const timer = setTimeout(() => reject(new Error(`timeout: ${method}`)), 20000);
  waiting.set(n, (m) => { clearTimeout(timer); resolve(m); });
  child.stdin.write(JSON.stringify({ jsonrpc: '2.0', id: n, method, params }) + '\n');
});

await send('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'smoke', version: '1' } });
child.stdin.write(JSON.stringify({ jsonrpc: '2.0', method: 'notifications/initialized' }) + '\n');
const res = await send('tools/call', { name: 'pcsx2_connect', arguments: { debug_port: 21512, pine_port: 28011 } });
const text = res.result.content.map((c) => c.text).join('\n');
console.log(text);
const inst = readJson(INSTANCE_FILE);
const pass = !res.result.isError && text.includes('DebugServer: connected') && !text.includes('21512');
console.log(pass ? `PASS (expected ports ${inst.debugPort}/${inst.pinePort})` : 'FAIL');
child.stdin.end();
process.exit(pass ? 0 : 1);
