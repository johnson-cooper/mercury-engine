#!/usr/bin/env node
// Create, launch and stop this worktree's private PCSX2 instance.
//   node tools/emulator/pcsx2-instance.mjs setup [--force]
//   node tools/emulator/pcsx2-instance.mjs launch [--elf path | --iso path | --bios]
//   node tools/emulator/pcsx2-instance.mjs stop | status
import { execFileSync, spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import {
  EMU_DIR, INSTANCE_FILE, RESERVED_PORTS, ROOT, RUN_FILE,
  findMcpServer, isOurEmulator, listeners, ourProcesses, readJson, writeJson,
} from './lib.mjs';

const DEBUG_BASE = 21520;
const PINE_BASE = 28020;
const DEFAULT_DEBUG_PORT = 21512;
const PCSX2_DIR = path.join(EMU_DIR, 'pcsx2');
const RUNTIME_DIRS = ['platforms', 'styles', 'imageformats', 'iconengines', 'tls', 'resources', 'translations', 'patches', 'cheats'];

const git = (...a) => execFileSync('git', ['-C', ROOT, ...a], { encoding: 'utf8' }).trim();

function sourceDir() {
  if (process.env.PCSX2_SOURCE_DIR) return process.env.PCSX2_SOURCE_DIR;
  // The MCP server ships inside the patched emulator folder: <dir>/pcsx2-mcp-server/dist/index.js
  return path.resolve(path.dirname(findMcpServer()), '..', '..');
}

/** Claim a port slot shared by all worktrees of this repository. */
function claimSlot() {
  const common = path.resolve(ROOT, git('rev-parse', '--git-common-dir'));
  const registry = path.join(common, 'ps2engine-emulator-slots.json');
  const lock = registry + '.lock';
  let fd;
  try { fd = fs.openSync(lock, 'wx'); } catch {
    throw new Error(`Another setup holds ${lock}. Retry; delete it only if no setup is running.`);
  }
  try {
    const slots = readJson(registry) ?? {};
    for (const wt of Object.keys(slots)) {
      if (wt !== ROOT && !fs.existsSync(path.join(wt, '.emu'))) delete slots[wt];
    }
    let slot = slots[ROOT];
    if (slot === undefined) {
      const used = new Set(Object.values(slots));
      for (slot = 1; slot <= 40; slot++) {
        if (!used.has(slot) && !listeners(DEBUG_BASE + slot).length && !listeners(PINE_BASE + slot).length) break;
      }
      if (slot > 40) throw new Error('No free emulator slot.');
      slots[ROOT] = slot;
      writeJson(registry, slots);
    }
    return slot;
  } finally {
    fs.closeSync(fd);
    fs.unlinkSync(lock);
  }
}

/**
 * The patched PCSX2 passes its DebugServer port as an immediate:
 * `mov ecx, 21512; call startDebugServer`. Rewrite that immediate in our copy.
 */
function patchDebugPort(exe, port) {
  const buf = fs.readFileSync(exe);
  const needle = Buffer.from([0xb9, DEFAULT_DEBUG_PORT & 0xff, DEFAULT_DEBUG_PORT >> 8, 0, 0]);
  const hits = [];
  const targets = new Set();
  for (let i = buf.indexOf(needle); i !== -1; i = buf.indexOf(needle, i + 1)) {
    // The call follows immediately, or after a 7-byte `sete [rip+x]` (0F 94 05).
    const call = buf[i + 5] === 0xe8 ? i + 5 : buf[i + 5] === 0x0f && buf[i + 6] === 0x94 && buf[i + 12] === 0xe8 ? i + 12 : -1;
    if (call < 0) continue;
    hits.push(i);
    targets.add(call + 5 + buf.readInt32LE(call + 1));
  }
  if (hits.length !== 3 || targets.size !== 1) {
    throw new Error(`Unrecognised PCSX2 build: ${hits.length} port sites, ${targets.size} targets (expected 3 and 1). Not patching.`);
  }
  for (const i of hits) buf.writeUInt32LE(port, i + 1);
  fs.writeFileSync(exe, buf);
}

function setIni(text, section, key, value) {
  const lines = text.split(/\r?\n/);
  let start = lines.indexOf(`[${section}]`);
  if (start < 0) { lines.push('', `[${section}]`); start = lines.length - 1; }
  let i = start + 1;
  for (; i < lines.length && !lines[i].startsWith('['); i++) {
    if (lines[i].split('=')[0].trim() === key) { lines[i] = `${key} = ${value}`; return lines.join('\n'); }
  }
  lines.splice(start + 1, 0, `${key} = ${value}`);
  return lines.join('\n');
}

function setup(force) {
  if (fs.existsSync(INSTANCE_FILE) && !force) {
    console.log('Instance already exists (use --force to rebuild):');
    return status();
  }
  const old = readJson(INSTANCE_FILE);
  if (old && ourProcesses(old).length) throw new Error('Stop the running instance first.');

  const src = sourceDir();
  const slot = claimSlot();
  const debugPort = DEBUG_BASE + slot;
  const pinePort = PINE_BASE + slot;
  if (RESERVED_PORTS.has(debugPort) || RESERVED_PORTS.has(pinePort)) throw new Error('Slot collides with default ports.');

  fs.mkdirSync(PCSX2_DIR, { recursive: true });
  for (const e of fs.readdirSync(src, { withFileTypes: true })) {
    const wanted = e.isDirectory() ? RUNTIME_DIRS.includes(e.name) : /\.(dll|exe)$/i.test(e.name) || e.name === 'qt.conf';
    if (wanted) fs.cpSync(path.join(src, e.name), path.join(PCSX2_DIR, e.name), { recursive: true });
  }
  fs.writeFileSync(path.join(PCSX2_DIR, 'portable.txt'), '');
  const exe = path.join(PCSX2_DIR, 'pcsx2-qt.exe');
  const sourceSha256 = createHash('sha256').update(fs.readFileSync(exe)).digest('hex');
  patchDebugPort(exe, debugPort);

  // Private BIOS copy: PCSX2 writes NVRAM next to the BIOS. .emu/ is git-ignored.
  let ini = fs.readFileSync(path.join(src, 'inis', 'PCSX2.ini'), 'utf8');
  const bios = /^\s*BIOS\s*=\s*(.+?)\s*$/m.exec(ini)?.[1];
  if (!bios) throw new Error('Source PCSX2.ini names no BIOS. Configure the source PCSX2 first.');
  fs.mkdirSync(path.join(PCSX2_DIR, 'bios'), { recursive: true });
  const stem = path.parse(bios).name.toLowerCase();
  for (const f of fs.readdirSync(path.join(src, 'bios'))) {
    if (path.parse(f).name.toLowerCase() === stem) fs.copyFileSync(path.join(src, 'bios', f), path.join(PCSX2_DIR, 'bios', f));
  }

  const folders = {
    Bios: 'bios', Snapshots: 'snaps', Savestates: 'sstates', MemoryCards: 'memcards', Logs: 'logs',
    Cheats: 'cheats', Patches: 'patches', Cache: 'cache', Textures: 'textures', InputProfiles: 'inputprofiles', Videos: 'videos',
  };
  for (const [k, v] of Object.entries(folders)) ini = setIni(ini, 'Folders', k, v);
  ini = setIni(ini, 'EmuCore', 'EnablePINE', 'true');
  ini = setIni(ini, 'EmuCore', 'PINESlot', pinePort);
  ini = setIni(ini, 'EmuCore', 'HostFs', 'true');
  ini = setIni(ini, 'EmuCore', 'SaveStateOnShutdown', 'false');
  ini = setIni(ini, 'UI', 'ConfirmShutdown', 'false');
  ini = setIni(ini, 'UI', 'SetupWizardIncomplete', 'false');
  ini = setIni(ini, 'AutoUpdater', 'CheckAtStartup', 'false');
  // Left on, a sector read from a disc has made a frame late. The network
  // checks turn it on for their own runs and put it back.
  ini = setIni(ini, 'DEV9/Eth', 'EthEnable', 'false');
  // The source install may attach USB devices backed by files outside this
  // worktree (and in use by another instance); a private instance gets none.
  for (const port of ['USB1', 'USB2']) {
    ini = setIni(ini, port, 'Type', 'None');
    ini = ini.replace(new RegExp(`(\\[${port}\\][^\\[]*?)\\nMsd_ImagePathMsd *=[^\\n]*`), '$1');
  }
  // Drop the source install's game library so instances do not scan it.
  ini = ini.replace(/\[GameList\][\s\S]*?(?=\n\[|$)/, '[GameList]\n');
  fs.mkdirSync(path.join(PCSX2_DIR, 'inis'), { recursive: true });
  fs.writeFileSync(path.join(PCSX2_DIR, 'inis', 'PCSX2.ini'), ini);

  writeJson(INSTANCE_FILE, { slot, debugPort, pinePort, exe, source: src, sourceSha256 });
  status();
}

async function launch(args) {
  const inst = readJson(INSTANCE_FILE);
  if (!inst) throw new Error('No instance. Run setup first.');
  const prior = ourProcesses(inst);
  if (prior.length) throw new Error(`Already running (pid ${prior.join(', ')}). Run stop first.`);
  // PCSX2 sets SO_REUSEADDR, so a taken port would be shared silently. Check first.
  for (const p of [inst.debugPort, inst.pinePort]) {
    if (listeners(p).length) throw new Error(`Port ${p} is already in use by pid ${listeners(p)}.`);
  }
  const argv = [];
  const elfAt = args.indexOf('--elf');
  if (elfAt >= 0) {
    const elf = path.resolve(args[elfAt + 1] ?? '');
    if (!fs.existsSync(elf)) throw new Error(`ELF not found: ${elf}`);
    argv.push('-batch', '-fastboot', '-elf', elf);
  } else if (args.includes('--iso')) {
    const iso = path.resolve(args[args.indexOf('--iso') + 1] ?? '');
    if (!fs.existsSync(iso)) throw new Error(`ISO not found: ${iso}`);
    argv.push('-batch', '-fastboot', iso);
  } else if (args.includes('--bios')) {
    argv.push('-batch', '-bios');
  }
  const child = spawn(inst.exe, argv, { cwd: path.dirname(inst.exe), detached: true, stdio: 'ignore' });
  await new Promise((res, rej) => { child.once('spawn', res); child.once('error', rej); });
  child.unref();
  writeJson(RUN_FILE, { pid: child.pid, startedAt: new Date().toISOString(), argv });

  if (!argv.length) return console.log(`Launched idle, pid ${child.pid}. Ports open when a game boots.`);
  const deadline = Date.now() + 30000;
  while (Date.now() < deadline) {
    const owners = listeners(inst.debugPort);
    if (owners.length) {
      if (owners.length === 1 && owners[0] === child.pid) {
        return console.log(`Running pid ${child.pid}; DebugServer ${inst.debugPort}; PINE ${inst.pinePort} (listeners: ${listeners(inst.pinePort).join(',') || 'none yet'})`);
      }
      child.kill();
      throw new Error(`Port ${inst.debugPort} is owned by pid ${owners}; stopped our instance.`);
    }
    // Ask the child itself: looking its path up can fail just after it starts.
    if (child.exitCode !== null || child.signalCode !== null) {
      throw new Error('Emulator exited early. See .emu/pcsx2/logs/emulog.txt');
    }
    await new Promise((r) => setTimeout(r, 500));
  }
  console.log(`pid ${child.pid} is running but DebugServer ${inst.debugPort} did not open in 30 s.`);
}

async function stop() {
  const inst = readJson(INSTANCE_FILE);
  if (!inst) return console.log('No instance. Run setup.');
  // Only ever terminate processes that run our own copy of the emulator.
  const pids = ourProcesses(inst);
  for (const pid of pids) {
    process.kill(pid);
    for (let i = 0; i < 20 && isOurEmulator(pid, inst); i++) await new Promise((r) => setTimeout(r, 250));
    console.log(`Stopped pid ${pid}.`);
  }
  if (!pids.length) console.log('Nothing is running from this worktree.');
  fs.rmSync(RUN_FILE, { force: true });
}

function status() {
  const inst = readJson(INSTANCE_FILE);
  if (!inst) return console.log('No instance. Run setup.');
  const pids = ourProcesses(inst);
  console.log(JSON.stringify({
    slot: inst.slot, debugPort: inst.debugPort, pinePort: inst.pinePort, exe: inst.exe,
    running: pids.length ? pids : false,
    debugListeners: listeners(inst.debugPort), pineListeners: listeners(inst.pinePort),
  }, null, 2));
}

const [cmd, ...args] = process.argv.slice(2);
try {
  if (process.platform !== 'win32') throw new Error('This tool currently supports Windows only.');
  if (cmd === 'setup') setup(args.includes('--force'));
  else if (cmd === 'launch') await launch(args);
  else if (cmd === 'stop') await stop();
  else if (cmd === 'status') status();
  else throw new Error('Usage: pcsx2-instance.mjs setup|launch|stop|status');
} catch (e) {
  console.error(e.message);
  process.exit(1);
}
