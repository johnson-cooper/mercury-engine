#!/usr/bin/env node
// Stdio proxy in front of the PCSX2 MCP server. The server takes ports only as
// pcsx2_connect arguments and defaults to the shared 21512/28011, so this pins
// them to this worktree's instance and fails closed otherwise.
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { INSTANCE_FILE, findMcpServer, listeners, ourProcesses, readJson } from './lib.mjs';

const server = spawn(process.execPath, [findMcpServer()], { stdio: ['pipe', 'pipe', 'inherit'] });
server.stdout.pipe(process.stdout);
server.on('exit', (code) => process.exit(code ?? 1));
process.stdin.on('end', () => server.stdin.end());

/** Returns the ports to use, or throws with the reason connecting would be unsafe. */
function safePorts() {
  const inst = readJson(INSTANCE_FILE);
  if (!inst) throw new Error('No emulator instance. Run: node tools/emulator/pcsx2-instance.mjs setup');
  const pids = ourProcesses(inst);
  if (!pids.length) {
    throw new Error('This worktree\'s emulator is not running. Run: node tools/emulator/pcsx2-instance.mjs launch --elf <file>');
  }
  if (pids.length > 1) throw new Error(`Several copies of this worktree's emulator share its ports (pids ${pids}). Run stop.`);
  for (const port of [inst.debugPort, inst.pinePort]) {
    const owners = listeners(port);
    if (owners.some((pid) => pid !== pids[0])) throw new Error(`Port ${port} is shared with another process (pids ${owners}).`);
  }
  return { debug_port: inst.debugPort, pine_port: inst.pinePort };
}

createInterface({ input: process.stdin, crlfDelay: Infinity }).on('line', (line) => {
  let msg;
  try { msg = JSON.parse(line); } catch { return server.stdin.write(line + '\n'); }
  if (msg.method === 'tools/call' && msg.params?.name === 'pcsx2_connect') {
    try {
      msg.params.arguments = { ...msg.params.arguments, ...safePorts() };
    } catch (e) {
      const result = { isError: true, content: [{ type: 'text', text: e.message }] };
      return process.stdout.write(JSON.stringify({ jsonrpc: '2.0', id: msg.id, result }) + '\n');
    }
  }
  server.stdin.write(JSON.stringify(msg) + '\n');
});
