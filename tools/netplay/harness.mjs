// What the long and the hostile runs share: cooking a game, running its server
// and scripted clients, reading their state checks and measuring memory.
import {execFile, execFileSync, spawn} from 'node:child_process';
import {createSocket} from 'node:dgram';
import {once} from 'node:events';
import {appendFileSync, existsSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';

export const GAMES = {
  arena: {title: 'Foundry Circuit', template: 'arena', server: 'netplay_arena_server', bot: 'netplay_arena_bot'},
  coop: {title: 'The Quiet Bell', template: 'rpg', server: 'netplay_rpg_server', bot: 'netplay_rpg_bot'},
  racing: {title: 'Sunspur Circuit', template: 'racing', server: 'netplay_racing_server', bot: 'netplay_racing_bot'},
};

export const CHECK_TICKS = 300; // a state check every five seconds

export function program(build, name) {
  for (const path of [join(build, 'Release', `${name}.exe`), join(build, `${name}.exe`), join(build, name)])
    if (existsSync(path)) return resolve(path);
  throw new Error(`${name} is not built in ${build}`);
}

export function cook(build, out, game) {
  const tool = program(build, 'p2cook'), project = join(out, `${game}-project`), pak = join(out, `${game}.pak`);
  execFileSync(tool, ['new', project, GAMES[game].title, GAMES[game].template], {stdio: 'ignore'});
  execFileSync(tool, ['cook', join(project, 'project.p2proj'), pak], {stdio: 'ignore'});
  return pak;
}

export async function freePort() {
  const socket = createSocket('udp4');
  socket.bind(0, '127.0.0.1');
  await once(socket, 'listening');
  const {port} = socket.address();
  socket.close();
  return port;
}

// A child whose lines go to a log and to `line`. `died` is set if it leaves
// without being asked to.
export function start(exe, args, log, line = () => {}) {
  writeFileSync(log, '', {flag: 'a'});
  const child = spawn(exe, args, {stdio: ['ignore', 'pipe', 'pipe']});
  const record = {child, pid: child.pid, stopping: false, died: null, tail: []};
  let rest = '';
  const take = data => {
    rest += data;
    const lines = rest.split(/\r?\n/);
    rest = lines.pop();
    if (!lines.length) return;
    appendFileSync(log, lines.join('\n') + '\n');
    for (const text of lines) {
      record.tail.push(text);
      if (record.tail.length > 40) record.tail.shift();
      line(text);
    }
  };
  child.stdout.on('data', take);
  child.stderr.on('data', take);
  record.done = once(child, 'exit').then(([code, signal]) => {
    if (!record.stopping) record.died = `exit ${code ?? signal}: ${record.tail.slice(-5).join(' | ')}`;
  });
  record.stop = async () => {
    record.stopping = true;
    if (child.exitCode === null && child.signalCode === null) child.kill();
    await record.done;
  };
  return record;
}

// Collects the blocks a server or a client writes: from "final tick N" to the
// "entities" line. `block` gets the tick and the lines.
export function checks(block) {
  let lines = null, tick = 0;
  return text => {
    const first = text.match(/^final tick (\d+)/);
    if (first) {
      lines = [text];
      tick = Number(first[1]);
    } else if (lines) {
      lines.push(text);
      if (text.startsWith('entities ')) {
        block(tick, lines.join('\n'));
        lines = null;
      }
    }
  };
}

// Working set and private bytes of each process, without blocking the relay.
export function memoryOf(pids) {
  if (process.platform !== 'win32') return Promise.resolve({});
  const command = `Get-Process -Id ${pids.join(',')} -ErrorAction SilentlyContinue | ` +
    'ForEach-Object { "$($_.Id) $($_.WorkingSet64) $($_.PrivateMemorySize64)" }';
  return new Promise(done => execFile('powershell', ['-NoProfile', '-Command', command], (error, out) => {
    const found = {};
    for (const [, pid, working, own] of String(out).matchAll(/(\d+) (\d+) (\d+)/g))
      found[pid] = {working: Number(working), own: Number(own)};
    done(found);
  }));
}

export function options(defaults) {
  const given = {...defaults};
  const args = process.argv.slice(2);
  for (let i = 0; i < args.length; i += 2) {
    const name = args[i].replace(/^--/, '');
    if (!(name in given) || args[i + 1] === undefined) {
      console.error(`Unknown or incomplete option ${args[i]}; known: ${Object.keys(defaults).join(', ')}`);
      process.exit(2);
    }
    given[name] = typeof defaults[name] === 'number' ? Number(args[i + 1]) : args[i + 1];
  }
  return given;
}
