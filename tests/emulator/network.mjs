// The PS2 builds of the arena and of the co-op role-playing game against their
// dedicated servers, over PCSX2's emulated Ethernet adapter. Run from the
// repository root with this worktree's private instance stopped:
//   node tests/emulator/network.mjs <p2cook> <netplay_arena_server> <netplay_arena_desktop>
//        <netplay_rpg_server> <netplay_rpg_desktop> [LAN IPv4]
// P2E_NETWORK_ONLY=arena or coop runs one game's checks; lobby runs only the
// arena's server lifecycle (three matches over a rotation of two maps); race runs the
// networked race alone (netplay_racing_server, netplay_racing_bot and netplay_racing_desktop,
// found beside the arena's): the console races three laps against a desktop client and a bot
// with a computer car over a lossy, late link, twice. P2E_NETWORK_SOAK=30
// runs, in place of the checks, 30 minutes of each game (or of the one named)
// with a changing bad network, restarts and clients that come and go
// (network_soak.mjs); it needs netplay_arena_bot and netplay_rpg_bot beside
// the servers.
//
// The console's datagrams go to a relay on this computer's private LAN address
// (PCSX2's Sockets backend does not reach 127.0.0.1), which hands them to the
// server on 127.0.0.1 and can drop some of them. The address is found at run
// time, or given as the last argument or P2E_LAN_ADDRESS.
import assert from 'node:assert/strict';
import {execFileSync, spawn, spawnSync} from 'node:child_process';
import {createSocket} from 'node:dgram';
import {once} from 'node:events';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync} from 'node:fs';
import {networkInterfaces} from 'node:os';
import {basename, join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {dirname} from 'node:path';
import {EMU_DIR, RUN_FILE, readJson} from '../../tools/emulator/lib.mjs';
import {setIni, superblock} from './card.mjs';
import {prepareSoak} from './network_soak.mjs';
import {stageRuntime} from './stage.mjs';

const [cook, serverExe, desktopExe, rpgServerExe, rpgDesktopExe, given] = process.argv.slice(2);
assert(cook && serverExe && desktopExe && rpgServerExe && rpgDesktopExe,
       'Usage: node tests/emulator/network.mjs <p2cook> <arena server> <arena desktop client> ' +
       '<rpg server> <rpg desktop client> [LAN IPv4]');
for (const file of [cook, serverExe, desktopExe, rpgServerExe, rpgDesktopExe])
  assert(existsSync(file), `${file} is not built`);
const only = process.env.P2E_NETWORK_ONLY;
assert(!only || ['arena', 'coop', 'lobby', 'race'].includes(only), 'P2E_NETWORK_ONLY is arena, coop, lobby or race');
const sibling = (exe, name) => join(dirname(exe), basename(exe).replace(/arena/, name));
const racingServerExe = sibling(serverExe, 'racing'), racingDesktopExe = sibling(desktopExe, 'racing'),
      racingBotExe = sibling(serverExe, 'racing').replace('server', 'bot');
if (only === 'race') for (const file of [racingServerExe, racingDesktopExe, racingBotExe]) assert(existsSync(file), `${file} is not built`);
// The long run in place of the checks (tests/emulator/network_soak.mjs).
const soakMinutes = Number(process.env.P2E_NETWORK_SOAK ?? 0);

const privateAddress = /^(?:10\.|192\.168\.|172\.(?:1[6-9]|2\d|3[01])\.)/;
const lans = Object.entries(networkInterfaces())
  .filter(([name]) => !/vEthernet|WSL|Virtual|VMware|Hyper-V|Loopback|docker|tun|tap/i.test(name))
  .flatMap(([, list]) => list).filter(a => a.family === 'IPv4' && !a.internal && privateAddress.test(a.address));
const lan = given || process.env.P2E_LAN_ADDRESS || lans[0]?.address;
assert(lan && privateAddress.test(lan), 'No private LAN address: pass it as the last argument');

const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), emulog = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const original = readFileSync(ini, 'utf8');
assert.match(original, /^EthApi\s*=\s*Sockets\s*$/mi, 'Configure Sockets on the private instance');
assert.match(original, /^ExtraMemory\s*=\s*false\s*$/mi);

mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/network-'));
console.log(root);

/* --- The builds: two templates with the network feature --------------------- */

// `sources` are copied into the console's code, the first as its test driver.
function build(folder, title, template, sources, wraps, startup) {
  const project = join(root, folder + 'project'), stage = join(root, folder + 'stage');
  execFileSync(cook, ['new', project, title, template], {stdio: 'ignore'});
  const manifest = join(project, 'project.p2proj');
  const settings = JSON.parse(readFileSync(manifest));
  assert(!settings.features.includes('network'), 'A new project must not have the network');
  settings.features.push('network');
  if (startup) settings.startupScene = startup; // the networked race is the console's first scene
  writeFileSync(manifest, JSON.stringify(settings, null, 2));
  stageRuntime(stage, project);
  const yaml = join(stage, 'ps2.yaml');
  execFileSync(cook, ['ps2yaml', manifest, 'runtime/ps2/staged.yaml', yaml]);
  const text = readFileSync(yaml, 'utf8');
  assert(text.includes('P2E_FEATURE_NETWORK=1') && text.includes('ldflags: ['));
  const driver = `P2E_FEATURE_NETWORK=1, P2E_PROFILE=1${soakMinutes ? ', P2E_SOAK=1' : ''}`;
  writeFileSync(yaml, text.replace('P2E_FEATURE_NETWORK=1', driver)
    .replace('ldflags: [', `ldflags: [${wraps.map(w => `"-Wl,--wrap=${w}", `).join('')}`));
  copyFileSync(sources[0], join(stage, 'ps2/ee/network_test.c'));
  for (const header of sources.slice(1)) copyFileSync(header, join(stage, 'ps2/ee', basename(header)));
  const run = spawnSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
  if (run.error) throw run.error;
  const output = (run.stdout ?? '') + (run.stderr ?? '');
  writeFileSync(join(root, folder + 'build.log'), output);
  assert.equal(run.status, 0, `PS2Build failed: ${join(root, folder + 'build.log')}`);
  assert.doesNotMatch(output, /\bwarning:/i);
  const bin = join(stage, 'build/bin'), pak = join(bin, 'GAME.PAK');
  execFileSync(cook, ['cook', manifest, pak], {stdio: 'ignore'});
  return {project, manifest, settings, bin, pak, elf: join(bin, 'game.elf'), config: join(bin, 'NETWORK.CFG')};
}

const arena = only === 'race' ? null : build('', 'Foundry Circuit', 'arena', ['tests/emulator/network.c', 'tools/netplay/arena_tool.h'],
  ['network_held', 'network_frame', 'audio_update', 'profile_frame', 'p2e_predict_command',
   'p2e_predict_reconcile', 'p2e_predict_show', 'p2e_interpolate_push', 'p2e_interpolate_advance',
   'p2e_interpolate_write', ...(soakMinutes ? ['p2e_actor_move', 'p2e_udp_receive'] : [])]);
const coop = only === 'race' ? null : build('coop-', 'The Quiet Bell', 'rpg',
  ['tests/emulator/network_rpg.c', 'tools/netplay/rpg_bot.h', 'tools/netplay/rpg_tool.h'],
  ['network_held', 'network_frame', 'audio_update', 'profile_frame']);
// The race: the console's first scene is the networked one, so that its build is the race's client.
const race = only && only !== 'race' ? null : build('race-', 'Sunspur Circuit', 'racing', ['tests/emulator/network_race.c'],
  ['network_held', 'network_frame', 'audio_update', 'profile_frame', 'p2e_vehicle_advance', 'p2e_vehicle_restore',
   'p2e_vehicle_pose', 'p2e_vehicle_computer', 'p2e_vehicle_follow'], 'scenes/online.p2scene');
const {project, manifest, settings, pak} = arena ?? {};
let running = arena ?? race; // whose ELF the console boots

// The same game with one thing moved: other content, which the server refuses.
const otherPak = join(root, 'OTHER.PAK');
if (arena) {
  const sceneFile = join(project, settings.startupScene), kept = readFileSync(sceneFile);
  const scene = JSON.parse(kept);
  scene.entities.find(e => e.components.meshRenderer).components.transform3d.position[0] += 0.25;
  writeFileSync(sceneFile, JSON.stringify(scene));
  execFileSync(cook, ['cook', manifest, otherPak], {stdio: 'ignore'});
  writeFileSync(sceneFile, kept);
}

/* --- The relay -------------------------------------------------------------- */

// delay and jitter are milliseconds added to each way; jitter reorders.
const relay = {server: 0, loss: 0, delay: 0, jitter: 0, up: 0, down: 0, dropped: 0, largest: 0, downBytes: 0,
               upBytes: 0, flows: new Map()};
const later = send => {
  const ms = relay.delay + (relay.jitter ? chance() * relay.jitter / 100 : 0);
  if (!ms) return send();
  setTimeout(() => { try { send(); } catch { /* the sockets are closing */ } }, ms);
};
let seed = 0x4d333438;
const chance = () => {
  seed ^= seed << 13; seed >>>= 0; seed ^= seed >>> 17; seed ^= seed << 5; seed >>>= 0;
  return seed % 100;
};
const front = createSocket('udp4');
front.on('message', (bytes, peer) => {
  // Only this computer's own emulator.
  if (peer.address !== lan || !relay.server) return;
  const key = `${peer.address}:${peer.port}`;
  let flow = relay.flows.get(key);
  if (!flow) {
    if (relay.flows.size >= 64) return;
    flow = createSocket('udp4');
    flow.on('error', () => {}); // a server that is not there
    flow.on('message', reply => {
      if (chance() < relay.loss) return void relay.dropped++;
      relay.down++;
      relay.downBytes += reply.length;
      later(() => front.send(reply, peer.port, peer.address));
    });
    relay.flows.set(key, flow);
  }
  relay.largest = Math.max(relay.largest, bytes.length);
  if (chance() < relay.loss) return void relay.dropped++;
  relay.up++;
  relay.upBytes += bytes.length;
  const to = relay.server;
  later(() => flow.send(bytes, to, '127.0.0.1'));
});
front.bind(0, lan);
await once(front, 'listening');
const relayPort = front.address().port;

/* --- The server and the other player ---------------------------------------- */

const children = new Set();
function start(exe, args, name) {
  const child = spawn(exe, args, {stdio: ['ignore', 'pipe', 'pipe']});
  const record = {child, output: '', done: null};
  for (const stream of [child.stdout, child.stderr]) stream.on('data', data => { record.output += data; });
  record.done = once(child, 'exit').then(([code]) => {
    children.delete(record);
    writeFileSync(join(root, name + '.log'), record.output);
    return code;
  });
  children.add(record);
  return record;
}
async function stop(record) {
  if (record && children.has(record)) record.child.kill();
  if (record) await record.done;
}
let serverRuns = 0;
// The result checks keep the first result on show (--results 120) so that the
// server's last state and the console's can be compared; `extra` is for the
// lifecycle's own flags.
async function server(name, {pakFile = pak, result, afterResult, players = 2, extra = ['--results', '120']} = {}) {
  const portFile = join(root, `port-${++serverRuns}`);
  const args = ['--pak', pakFile, '--port', '0', '--port-file', portFile, '--players', String(players), '--join', '0',
                ...extra];
  if (result) args.push('--result', result, '--after-result', String(afterResult));
  const record = start(serverExe, args, name);
  for (let i = 0; i < 100 && !existsSync(portFile); i++) await delay(100);
  relay.server = Number(readFileSync(portFile, 'utf8'));
  record.port = relay.server;
  return record;
}
const opponent = (to, name) => start(desktopExe, ['--pak', pak, '--port', String(to.port), '--pattern', 'hunt'], name);

/* --- The console ------------------------------------------------------------ */

let log = '';
const read = () => (log = existsSync(emulog) ? readFileSync(emulog, 'utf8') : '');
// Wait for `pattern` in what the console has printed since `from`.
async function until(pattern, seconds, from = 0) {
  const deadline = Date.now() + seconds * 1000;
  for (;;) {
    const match = read().slice(from).match(pattern);
    assert.doesNotMatch(log, /P2E (ERROR|CRASH|scripts unresolved)/, log.slice(-2000));
    if (match) return match;
    assert(Date.now() < deadline, `No ${pattern} within ${seconds} s:\n${log.slice(-3000)}`);
    await delay(250);
  }
}
const state = (name, seconds, from) => until(new RegExp(`P2E net state=${name} `), seconds, from);
// The server's lifecycle as the console reports it: it is connected ("playing" to
// the client) from the first snapshot and the match is another matter.
const lifecycle = (name, seconds, from) =>
  until(new RegExp(`P2E net state=playing [^\\r\\n]*match=${name}\\b`), seconds, from);
// Not execFileSync: that would hold up the relay, and every datagram in it, for
// as long as the capture takes.
async function picture(name, settle = 700) {
  await delay(settle);
  const capture = spawn('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
    'tests/emulator/capture.ps1', '-ProcessId', String(readJson(RUN_FILE).pid), '-Out', join(root, name + '.png')],
    {stdio: ['ignore', 'ignore', 'inherit']});
  const [code] = await once(capture, 'exit');
  assert.equal(code, 0, `No picture ${name}`);
}
const writeConfig = lines => writeFileSync(running.config, `server=${lan}\r\nport=${relayPort}\r\n${lines}`);

// One boot with its own memory card folder and network settings in the emulator.
// `configure` writes NETWORK.CFG before the console starts.
async function console_(name, ethernet, configure, body) {
  mkdirSync(join(EMU_DIR, 'pcsx2/memcards'), {recursive: true});
  const card = mkdtempSync(join(EMU_DIR, 'pcsx2/memcards/p2e-test-'));
  try {
    writeFileSync(join(card, '_pcsx2_superblock'), superblock());
    let text = setIni(original, 'Folders', 'MemoryCards', 'memcards');
    text = setIni(text, 'MemoryCards', 'Slot1_Filename', basename(card));
    text = setIni(text, 'MemoryCards', 'Slot1_Enable', 'true');
    text = setIni(text, 'MemoryCards', 'Slot2_Enable', 'false');
    text = setIni(text, 'DEV9/Eth', 'EthEnable', String(ethernet));
    text = setIni(text, 'DEV9/Eth', 'InterceptDHCP', 'true');
    writeFileSync(ini, text);
    rmSync(emulog, {force: true});
    log = '';
    configure();
    instance('launch', '--elf', running.elf);
    await body();
    assert.doesNotMatch(read(), /P2E (ERROR|CRASH|scripts unresolved|nettest replay exceeded budget)/);
  } finally {
    instance('stop');
    writeFileSync(ini, original);
    rmSync(card, {recursive: true, force: true});
    writeFileSync(join(root, name + '.console.log'), read());
    for (const record of [...children]) await stop(record);
    relay.server = 0;
    relay.loss = relay.delay = relay.jitter = 0;
  }
  console.log('PASS', name);
}

/* --- What is read from the console's log ------------------------------------ */

const numbers = line => Object.fromEntries([...line.matchAll(/(\w+)=(\d+)\b/g)].map(m => [m[1], Number(m[2])]));
const stateLines = result => result.split(/\r?\n/).filter(l => /^(final tick|actor \d|vars|entities)/.test(l));
const results = {};
if (arena) results.elf_bytes = statSync(arena.elf).size;
if (coop) results.coop_elf_bytes = statSync(coop.elf).size;
if (race) results.race_elf_bytes = statSync(race.elf).size;

// A match to its result, and the console's final state against the server's.
async function match(name, pictures, players = 2) {
  const resultFile = join(root, name + '.result.txt');
  const game = await server(name + '-server', {result: resultFile, afterResult: 900, players});
  await lifecycle('waiting', 60);
  const shot = label => picture(name === 'match' ? label : `${name}-${label}`);
  if (pictures && players === 2) await shot('waiting');
  const others = [];
  for (let i = 1; i < players; i++) others.push(opponent(game, `${name}-desktop-${i}`));
  await lifecycle('playing', 30);
  const from_ = {down: relay.downBytes, up: relay.upBytes, at: Date.now()};
  if (pictures) {
    await delay(4000);
    await shot('playing');
    await delay(3000);
    await shot('playing-later');
  }
  const done = await until(/P2E nettest end winner=(\d+) side=(\d+)/, 420);
  // Payload through the relay, for this console alone; the server runs on a
  // little after the result, which is in the time too.
  const seconds = (Date.now() - from_.at) / 1000;
  const rate = {down: Math.round((relay.downBytes - from_.down) / seconds),
                up: Math.round((relay.upBytes - from_.up) / seconds)};
  assert.equal(await game.done, 0, game.output);
  for (const other of others) await stop(other);
  if (pictures) await shot('after-result');
  // What the server had of the console's commands: slot 0, which joined first.
  const commands = numbers((game.output.match(/^slot 0 .+/m)?.[0] ?? '').replace(/(\w+) (\d+)/g, '$1=$2'));
  const server_ = stateLines(readFileSync(resultFile, 'utf8'));
  // The console prints its lines one by one, among the emulator's prefixes.
  const block = log.slice(log.indexOf('P2E nettest final'), done.index);
  const client = block.split(/\r?\n/).map(l => l.match(/(?:final tick|actor \d|vars|entities) .*/)?.[0].trimEnd())
    .filter(Boolean);
  assert.deepEqual(client, server_, `console:\n${client.join('\n')}\nserver:\n${server_.join('\n')}`);
  const cost = numbers(log.match(/P2E nettest cost=match .+/)[0]);
  const memory = numbers(log.match(/P2E mem .+/g).at(-1));
  const net = numbers(log.match(/P2E net state=playing .+/g).at(-1));
  const feel = numbers(log.match(/P2E nettest feel=match .+/)[0]);
  const predicted = numbers(log.match(/P2E nettest predicted .+/)[0]);
  assert.equal(client.filter(l => /^actor /.test(l)).length, players);
  assert.equal(predicted.actors, players);
  assert(predicted.commands > 300 && predicted.reconciled > 30 && predicted.overflow === 0);
  assert(commands.applied > 300 && commands.neutral < 60, `commands missing at the server: ${game.output}`);
  results[name] = {winner: Number(done[1]), side: Number(done[2]), state: client, cost, feel, predicted, rate,
                   commands,
                   memory, net, players,
                   relay: {up: relay.up, down: relay.down, dropped: relay.dropped, largest: relay.largest}};
  console.log(name, client.join(' | '));
  console.log(name, 'cost', cost, 'feel', feel, 'memory', memory);
  console.log(name, 'predicted', predicted, 'bytes/s', rate, 'server slot', commands);
  assert(cost.frames > 600 && cost.sounds > 0 && net.datagrams > 100);
  assert.equal(cost.late, 0, 'late frames while connected');
  relay.up = relay.down = relay.dropped = 0;
}

/* --- The server's lifecycle ------------------------------------------------- */

// The server keeps running: a ready check, a countdown, play to the time limit,
// the results, the next map of a rotation of two. The console is seat 0.
async function lobby(matches = 3) {
  const logFile = join(root, 'lobby-events.log');
  const game = await server('lobby-server', {players: 3, extra: ['--rotation', '1,2', '--ready', 'yes', '--countdown', '3',
    '--results', '6', '--time-limit', '25', '--min-players', '2', '--log', logFile, '--stats', '10']});
  await lifecycle('waiting', 60);
  const from_ = {down: relay.downBytes, up: relay.upBytes, at: Date.now()};
  const other = opponent(game, 'lobby-desktop');
  const botExe = join(serverExe, '..', basename(serverExe).replace('server', 'bot'));
  assert(existsSync(botExe), `${botExe} is not built`);
  const bot = start(botExe, ['--pak', pak, '--port', String(game.port)], 'lobby-bot');
  await lifecycle('ready', 60);
  await picture('lobby-ready');
  await lifecycle('countdown', 30);
  await picture('lobby-countdown');
  await lifecycle('playing', 30);
  await delay(2000);
  await picture('lobby-playing');
  // Each match ends on its time limit; wait for the last one to end.
  const text = () => (existsSync(logFile) ? readFileSync(logFile, 'utf8') : '');
  const deadline = Date.now() + (matches + 1) * 90000;
  while (!new RegExp(`match ${matches} ended`).test(text())) {
    assert.doesNotMatch(read(), /P2E (ERROR|CRASH|scripts unresolved)/, read().slice(-2000));
    assert(Date.now() < deadline, `No match ${matches} ended:\n${text()}\n${read().slice(-2000)}`);
    await delay(500);
  }
  await lifecycle('results', 30);
  await picture('lobby-results');
  const seconds = (Date.now() - from_.at) / 1000;
  const rate = {down: Math.round((relay.downBytes - from_.down) / seconds),
                up: Math.round((relay.upBytes - from_.up) / seconds)};
  const entered = [...read().matchAll(/P2E net entered scene=(\d+) tick=\d+ result=0/g)].map(m => Number(m[1]));
  const cost = numbers(log.match(/P2E nettest cost=running .+/g).at(-1));
  // Memory from the first load of a map on: nothing grows over the matches that follow.
  const afterFirstLoad = log.slice(log.indexOf('P2E net entered'));
  const mems = afterFirstLoad.match(/P2E mem .+/g).map(numbers);
  const rotated = [...text().matchAll(/match (\d+) begins on map (\d+)/g)].map(m => [Number(m[1]), Number(m[2])]);
  await stop(other);
  await stop(bot);
  await stop(game);
  const server_ = text();
  results.lobby = {matches: rotated, entered, cost, rate, seconds, memory_first: mems[0], memory_last: mems.at(-1),
                   loads: cost.loads, log_lines: server_.split('\n').length};
  console.log('lobby', JSON.stringify(results.lobby));
  assert(rotated.length >= matches && rotated.every(([n, map]) => map === ((n - 1) % 2) + 1), `rotation: ${rotated}`);
  assert(entered.length >= matches - 1 && new Set(entered).size === 2, `the console followed: ${entered}`);
  assert.match(server_, /rotation: map 2 of 2/);
  assert.equal(mems.at(-1).heap, mems[0].heap, 'the heap grew over the matches');
  assert(mems.at(-1).stack_used - mems[0].stack_used < 1024, 'the stack grew over the matches');
  assert.match(server_, /join seat 0/);
  assert(cost.late === 0 && cost.loads >= matches - 1 && cost.frames > 1800, `frames: ${JSON.stringify(cost)}`);
  assert(!/\b\d+\.\d+\.\d+\.\d+:\d+/.test(server_), 'the log names no address');
  relay.up = relay.down = relay.dropped = 0;
}

/* --- The networked race ------------------------------------------------------ */

// What the server printed of each race it ended, and what the console held at each one's results.
const serverRaces = text => [...text.matchAll(/^result (\d+) map (\d+) scene (\d+) ticks (\d+) cars (\d+) seated (\d+) timed_out (\d)\r?\n((?:car \d .+\r?\n?){1,4})/gm)]
  .map(m => ({number: Number(m[1]), ticks: Number(m[4]), cars: Number(m[5]), seated: Number(m[6]), timedOut: Number(m[7]),
              car: m[8].trim().split(/\r?\n/).map(l => numbers(l.replace(/(\w+) (\d+)/g, '$1=$2')))}));
const consoleRaces = text => text.split(/P2E nettest result /).slice(1).map(block => ({
  head: numbers(block.split(/\r?\n/)[0]),
  car: [...block.matchAll(/P2E nettest car (n=\d+ place=\d+ finished=\d+ laps=\d+ finish_steps=\d+)/g)].map(m => numbers(m[1])),
  predicted: numbers(block.match(/P2E nettest predicted .+/)?.[0] ?? ''),
  feel: numbers(block.match(/P2E nettest feel=race .+/)?.[0] ?? '')}));

// Two races in a row: the console (seat 0), a desktop client driving by itself (seat 1), a bot (seat 2)
// and one computer car, over a lossy and late link, the same track twice.
async function raceChecks() {
  const logFile = join(root, 'race-events.log');
  const portFile = join(root, `port-${++serverRuns}`);
  const game = start(racingServerExe, ['--pak', race.pak, '--port', '0', '--port-file', portFile, '--join', '0',
    '--players', '3', '--ai', '1', '--countdown', '3', '--results', '12', '--grace', '60', '--log', logFile,
    '--stats', '10'], 'race-server');
  for (let i = 0; i < 100 && !existsSync(portFile); i++) await delay(100);
  relay.server = game.port = Number(readFileSync(portFile, 'utf8'));
  relay.loss = 10;
  relay.delay = 40;
  relay.jitter = 20;
  await lifecycle('waiting', 60);
  const from_ = {down: relay.downBytes, up: relay.upBytes, at: Date.now()};
  const other = start(racingDesktopExe, ['--pak', race.pak, '--port', String(game.port), '--pattern', 'drive'], 'race-desktop');
  const bot = start(racingBotExe, ['--pak', race.pak, '--port', String(game.port), '--seed', '7'], 'race-bot');
  await lifecycle('countdown', 60);
  await picture('race-countdown');
  await lifecycle('playing', 30);
  await delay(5000);
  await picture('race-playing');
  await delay(25000);
  await picture('race-playing-later');
  await until(/P2E nettest result race=1 /, 300);
  await picture('race-results');
  await until(/P2E nettest result race=2 /, 400);
  const seconds = (Date.now() - from_.at) / 1000;
  const rate = {down: Math.round((relay.downBytes - from_.down) / seconds),
                up: Math.round((relay.upBytes - from_.up) / seconds)};
  const text = () => (existsSync(logFile) ? readFileSync(logFile, 'utf8') : '');
  const mems = log.slice(log.indexOf('P2E nettest result race=1 ')).match(/P2E mem .+/g).map(numbers);
  await picture('race-results-2');
  await stop(other);
  await stop(bot);
  await stop(game);
  const server_ = serverRaces(game.output), mine = consoleRaces(log);
  assert.equal(server_.length, 2, game.output);
  assert.equal(mine.length, 2, 'the console printed no two results');
  for (let i = 0; i < 2; i++) {
    const slot = mine[i].head.slot;
    assert.equal(slot, 0, 'the console took seat 0');
    assert.equal(mine[i].head.cars, 4);
    assert.equal(server_[i].cars, 4);
    // The console holds what the server decided: the place, the finish and its time, for every car.
    for (let n = 0; n < 4; n++) {
      const s = server_[i].car[n], c = mine[i].car[n];
      assert.equal(c.place, s.place, `race ${i + 1} car ${n} place: ${JSON.stringify(c)} against ${JSON.stringify(s)}`);
      assert.equal(c.finished, s.finished, `race ${i + 1} car ${n} finished`);
      assert.equal(c.finish_steps, s.finish_steps, `race ${i + 1} car ${n} finish time`);
      assert.equal(c.laps, s.laps, `race ${i + 1} car ${n} laps`);
    }
    // The console finished its three laps.
    assert(mine[i].car[0].finished === 1 && mine[i].car[0].laps === 3, `the console did not finish race ${i + 1}: ${JSON.stringify(mine[i].car[0])}`);
    assert.equal(server_[i].timedOut, 0);
  }
  const cost = numbers(log.match(/P2E nettest cost=race .+/g).at(-1));
  const feel = numbers(log.match(/P2E nettest feel=race .+/g).at(-1));
  const predicted = numbers(log.match(/P2E nettest predicted .+/g).at(-1));
  const work = numbers(log.match(/P2E nettest work=race .+/g).at(-1));
  const net = numbers(log.match(/P2E net state=playing .+/g).at(-1));
  const seats = game.output.split(/\r?\n/).filter(l => /^(slot|snapshot bytes|step us|tick us|datagrams|payload|state bytes)/.test(l));
  results.race = {races: mine.map((m, i) => ({console: m.car, server: server_[i].car, ticks: server_[i].ticks})), cost, feel, work,
                  predicted, rate, seconds, net, memory_first: mems[0], memory_last: mems.at(-1), seats,
                  relay: {up: relay.up, down: relay.down, dropped: relay.dropped, largest: relay.largest},
                  server_log_lines: text().split('\n').length};
  console.log('race', JSON.stringify(results.race));
  assert(cost.frames > 3600 && net.datagrams > 1000, `frames: ${JSON.stringify(cost)}`);
  assert.equal(cost.late, 0, 'late frames outside a scene load');
  assert(predicted.commands > 3000 && predicted.reconciled > 300, JSON.stringify(predicted));
  assert(predicted.most_replayed <= 24, `replay: ${JSON.stringify(predicted)}`);
  assert.equal(mems.at(-1).heap, mems[0].heap, 'the heap grew between the races');
  assert(mems.at(-1).stack_used - mems[0].stack_used < 1024, 'the stack grew between the races');
  assert(results.race.relay.dropped > 100, 'the link was not lossy');
  assert(feel.advance_max_us < 8000, `a frame of replay took ${feel.advance_max_us} us, over the 8 ms the race is allowed`);
  assert(!/\b\d+\.\d+\.\d+\.\d+:\d+/.test(text()), 'the log names no address');
  relay.up = relay.down = relay.dropped = 0;
}

/* --- The co-op role-playing game -------------------------------------------- */

const coopLines = text => text.split(/\r?\n/)
  .map(l => l.match(/(?:final tick|vars|items|quests|equipped|dialogue|entities) .*/)?.[0].trimEnd()).filter(Boolean);
async function said(record, pattern, seconds) {
  const deadline = Date.now() + seconds * 1000;
  while (!pattern.test(record.output)) {
    assert(Date.now() < deadline, `No ${pattern} within ${seconds} s:\n${record.output.slice(-2000)}`);
    await delay(100);
  }
}

// One game to its ending. The player who sits first picks the combat rules: the
// console's traveller takes real time, the desktop one is told. With `rejoin`
// the desktop player is stopped in the vault and another takes the seat.
async function party(name, {consoleFirst, rules, rejoin}) {
  const resultFile = join(root, name + '.result.txt');
  const portFile = join(root, `port-${++serverRuns}`);
  const game = start(rpgServerExe, ['--pak', coop.pak, '--port', '0', '--port-file', portFile, '--join', '0',
    '--result', resultFile, '--after-result', '900'], name + '-server');
  for (let i = 0; i < 100 && !existsSync(portFile); i++) await delay(100);
  relay.server = Number(readFileSync(portFile, 'utf8'));
  let desktops = 0;
  const desktop = () => start(rpgDesktopExe, ['--pak', coop.pak, '--port', String(relay.server), '--pattern', 'bot',
    '--rules', rules, '--result', join(root, `${name}-desktop-${desktops + 1}.result.txt`)],
    `${name}-desktop-${++desktops}`);
  let other;
  if (consoleFirst) {
    await state('waiting', 60);
    other = desktop();
  } else {
    other = desktop();
    await said(game, /seat 1 taken/, 30);
  }
  await state('playing', 60);
  const from_ = {down: relay.downBytes, up: relay.upBytes, at: Date.now()};

  const taken = new Set();
  let rejoined = !rejoin, done = null;
  const deadline = Date.now() + 480000;
  while (!done) {
    for (const [, shot] of read().matchAll(/P2E nettest shot (\w+)/g)) {
      if (taken.has(shot)) continue;
      taken.add(shot);
      await picture(`${name}-${shot}`, 0);
      if (shot === 'vault' && !rejoined) {
        rejoined = true;
        const seat = consoleFirst ? 2 : 1;
        const before = game.output.length;
        await stop(other);
        await said({get output() { return game.output.slice(before); }}, new RegExp(`seat ${seat} free`), 20);
        await delay(3000); // the console plays on alone
        taken.add('away'); // photographed here, while the seat is empty
        await picture(`${name}-away`, 0);
        other = desktop();
        await said({get output() { return game.output.slice(before); }}, new RegExp(`seat ${seat} taken`), 20);
      }
    }
    assert.doesNotMatch(log, /P2E (ERROR|CRASH|scripts unresolved)/, log.slice(-2000));
    done = read().match(/P2E nettest end slot=.+/)?.[0];
    assert(Date.now() < deadline, `The party did not finish:\n${game.output.slice(-2000)}\n${log.slice(-2000)}`);
    await delay(200);
  }
  const seconds = (Date.now() - from_.at) / 1000;
  const rate = {down: Math.round((relay.downBytes - from_.down) / seconds),
                up: Math.round((relay.upBytes - from_.up) / seconds)};
  assert.equal(await game.done, 0, game.output);
  assert.equal(await other.done, 0, other.output);

  const server_ = coopLines(readFileSync(resultFile, 'utf8'));
  const block = log.slice(log.indexOf('P2E nettest final'), log.indexOf('P2E nettest end '));
  const client = coopLines(block);
  assert.equal(server_.length, 7, server_.join('\n'));
  assert.deepEqual(client, server_, `console:\n${client.join('\n')}\nserver:\n${server_.join('\n')}`);
  assert.deepEqual(coopLines(readFileSync(join(root, `${name}-desktop-${desktops}.result.txt`), 'utf8')), server_);
  const cost = numbers(log.match(/P2E nettest cost=match .+/)[0]);
  const memory = numbers(log.match(/P2E mem .+/g).at(-1));
  const end = numbers(done);
  const net = numbers(log.match(/P2E net state=playing .+/g).at(-1));
  const seats = game.output.split(/\r?\n/).filter(l => /^(seat|slot|snapshot bytes|step us)/.test(l));
  results[name] = {rules, console_slot: end.slot, state: client, cost, memory, end, net, rate, seconds, seats,
                   relay: {up: relay.up, down: relay.down, dropped: relay.dropped, largest: relay.largest}};
  console.log(name, client.join(' | '));
  console.log(name, 'cost', cost, 'end', end, 'memory', memory, 'bytes/s', rate);
  console.log(name, seats.join('\n'));
  assert.equal(end.slot, consoleFirst ? 0 : 1);
  assert(cost.frames > 1800 && cost.sounds > 0 && end.loads >= 2);
  assert.equal(cost.late, 0, 'late frames outside a scene load');
  relay.up = relay.down = relay.dropped = 0;
}

async function coopChecks(dhcp) {
  running = coop;
  let address = '';
  await console_('coop', true, dhcp, async () => {
    address = (await until(/P2E net address=(\d+\.\d+\.\d+\.\d+)/, 60))[1];
    await party('coop', {consoleFirst: true, rules: 'real'});
  });
  // The console sits second, turns are taken, datagrams are lost and late, and
  // the other player leaves and comes back.
  const fixed = () => writeConfig(
    `ip=${address}\r\nnetmask=255.255.255.0\r\ngateway=${address.replace(/\d+$/, '1')}\r\n`);
  await console_('coop-turns', true, fixed, async () => {
    relay.loss = 10;
    relay.delay = 40;
    relay.jitter = 20;
    await party('coop-turns', {consoleFirst: false, rules: 'turns', rejoin: true});
    assert(results['coop-turns'].relay.dropped > 50);
  });
  running = arena;
}

async function arenaChecks(dhcp) {
  let address = '';
  if (only === 'lobby') {
    await console_('lobby', true, dhcp, lobby);
    return;
  }
  await console_('match', true, dhcp, async () => {
    address = (await until(/P2E net address=(\d+\.\d+\.\d+\.\d+)/, 60))[1];
    await match('match', true);
  });

  // A fixed address, a tenth of all datagrams dropped each way and the rest
  // late: 40 to 60 ms each way, out of order among themselves.
  const fixed = () => writeConfig(
    `ip=${address}\r\nnetmask=255.255.255.0\r\ngateway=${address.replace(/\d+$/, '1')}\r\n`);
  await console_('loss', true, fixed, async () => {
    relay.loss = 10;
    relay.delay = 40;
    relay.jitter = 20;
    await match('loss', true);
    assert(results.loss.relay.dropped > 50);
    assert(results.loss.net.rtt >= 5, 'the delay reached the console');
  });

  // Three desktop clients and the console: four people.
  await console_('four', true, dhcp, async () => {
    relay.loss = 5;
    relay.delay = 30;
    relay.jitter = 10;
    await match('four', true, 4);
  });

  // The server stops in the middle of a match and another one starts.
  await console_('restart', true, dhcp, async () => {
    const first = await server('restart-server-1');
    await lifecycle('waiting', 60);
    let other = opponent(first, 'restart-desktop-1');
    await lifecycle('playing', 30);
    await delay(6000);
    await stop(first);
    await stop(other);
    relay.server = 0;
    let from = read().length;
    await state('server-gone', 20, from);
    await picture('server-gone');
    await state('no-server', 40, from); // tried again from the pad, with nobody there
    from = read().length;
    const second = await server('restart-server-2');
    await lifecycle('waiting', 30, from);
    other = opponent(second, 'restart-desktop-2');
    await lifecycle('playing', 30, from);
    await delay(3000);
    await picture('rejoined');
    results.restart = {retries: log.match(/P2E nettest retry/g).length,
                       cost: numbers(log.match(/P2E nettest cost=running .+/g)?.at(-1) ?? '')};
  });

  // No settings file, then nobody listening, then a server with other content.
  await console_('settings', true, () => rmSync(arena.config, {force: true}), async () => {
    await state('bad-config', 60);
    assert.match(log, /P2E net config error="there is no NETWORK\.CFG beside GAME\.PAK"/);
    await picture('bad-config');
    writeFileSync(arena.config, 'server=\r\n');
    await until(/P2E net config error="line 1: set server to the server's address"/, 20);
    await picture('no-server-set');
    writeConfig('ip=dhcp\r\n');
    await state('no-server', 60);
    await picture('no-server');
    const from = read().length;
    await server('settings-server', {pakFile: otherPak});
    await state('rejected-content', 40, from);
    await picture('rejected-content');
  });

  // The lifecycle: a rotation of two maps, a ready check and a time limit, three
  // matches in a row with the console, a scripted desktop client and a bot.
  await console_('lobby', true, dhcp, lobby);

  await console_('adapter', false, dhcp, async () => {
    await state('no-adapter', 60);
    await picture('no-adapter');
  });

}

async function soakRuns() {
  for (const name of only ? [only] : ['coop', 'arena']) {
    const built = name === 'coop' ? coop : arena;
    running = built;
    const run = await prepareSoak({name, minutes: soakMinutes, root, lan, pak: built.pak, config: built.config,
                                   server: name === 'coop' ? rpgServerExe : serverExe, emulog});
    try {
      await console_(`soak-${name}`, true, run.configure, async () => {
        results[`soak-${name}`] = await run.body();
      });
    } finally {
      await run.close();
    }
    const done = results[`soak-${name}`];
    console.log(name, done);
    assert(!done.failed.length && !done.mismatches, `the long run failed: ${done.report}`);
  }
  running = arena;
}

try {
  const dhcp = () => writeConfig('ip=dhcp\r\n');
  if (soakMinutes) await soakRuns();
  else {
    if (only !== "arena" && only !== "lobby" && only !== 'race') await coopChecks(dhcp);
    if (only !== 'coop' && only !== 'race') await arenaChecks(dhcp);
    if (!only || only === 'race') {
      running = race;
      await console_('race', true, dhcp, async () => {
        await until(/P2E net address=(\d+\.\d+\.\d+\.\d+)/, 60);
        await raceChecks();
      });
    }
  }
  results.largest_datagram = relay.largest;
  writeFileSync(join(root, 'results.json'), JSON.stringify(results, null, 2));
  console.log(`PASS network: pictures and results.json in ${root}`);
} finally {
  writeFileSync(ini, original);
  for (const record of [...children]) await stop(record);
  for (const flow of relay.flows.values()) flow.close();
  front.close();
}
