// Shared helpers for per-worktree PCSX2 instances. Windows only for now.
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
export const EMU_DIR = path.join(ROOT, '.emu');
export const INSTANCE_FILE = path.join(EMU_DIR, 'instance.json');
export const RUN_FILE = path.join(EMU_DIR, 'run.json');
/** Ports belonging to the default PCSX2 install, which other projects use. */
export const RESERVED_PORTS = new Set([21512, 28011]);

export const readJson = (f) => (fs.existsSync(f) ? JSON.parse(fs.readFileSync(f, 'utf8')) : null);
export const writeJson = (f, v) => fs.writeFileSync(f, JSON.stringify(v, null, 2) + '\n');

/** Path of the installed PCSX2 MCP server entry point. */
export function findMcpServer() {
  if (process.env.PCSX2_MCP_SERVER) return process.env.PCSX2_MCP_SERVER;
  const appData = process.env.APPDATA ?? '';
  const desktop = readJson(path.join(appData, 'Claude', 'claude_desktop_config.json'));
  const fromDesktop = desktop?.mcpServers?.pcsx2?.args?.[0];
  if (fromDesktop && fs.existsSync(fromDesktop)) return fromDesktop;
  const codex = path.join(os.homedir(), '.codex', 'config.toml');
  if (fs.existsSync(codex)) {
    const m = /\[mcp_servers\.pcsx2\][^[]*?args\s*=\s*\[\s*['"]([^'"]+)['"]/.exec(fs.readFileSync(codex, 'utf8'));
    if (m && fs.existsSync(m[1])) return m[1];
  }
  throw new Error('PCSX2 MCP server not found. Set PCSX2_MCP_SERVER to its dist/index.js.');
}

/** PIDs listening on a local TCP port. More than one means two processes share it. */
export function listeners(port) {
  const out = execFileSync('netstat', ['-ano', '-p', 'tcp'], { encoding: 'utf8' });
  const pids = new Set();
  for (const line of out.split(/\r?\n/)) {
    const c = line.trim().split(/\s+/);
    if (c[0] === 'TCP' && c[3] === 'LISTENING' && c[1].endsWith(`:${port}`)) pids.add(Number(c[4]));
  }
  return [...pids];
}

export function exePath(pid) {
  try {
    return execFileSync('powershell', ['-NoProfile', '-Command', `(Get-Process -Id ${Number(pid)} -ErrorAction Stop).Path`],
      { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] }).trim();
  } catch {
    return null;
  }
}

/**
 * Every live process running this worktree's own emulator copy, however it was
 * started (this tool or the editor's Build and Run).
 */
export function ourProcesses(instance) {
  const exe = path.resolve(instance.exe).replaceAll("'", "''");
  const out = execFileSync('powershell', ['-NoProfile', '-Command',
    `Get-Process pcsx2-qt -ErrorAction SilentlyContinue | Where-Object Path -eq '${exe}' | ForEach-Object Id; exit 0`],
  { encoding: 'utf8' });
  return out.split(/\s+/).filter(Boolean).map(Number);
}

/** True only if `pid` is a live process running this worktree's own emulator copy. */
export function isOurEmulator(pid, instance) {
  const p = exePath(pid);
  return !!p && path.resolve(p).toLowerCase() === path.resolve(instance.exe).toLowerCase();
}
