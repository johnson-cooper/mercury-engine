// A long, bad session of the two networked games on this computer: the real
// dedicated server, scripted clients (netplay_*_bot) over UDP through the
// relay, and a plan of stretches that change the network, stop clients and the
// server, and check after each that every client agrees with its server.
//
//   node tools/netplay/soak.mjs [--build build] [--out <new folder>]
//       [--minutes 30] [--game all|both|arena|coop|racing] [--seed 1]   (both: arena and coop)
//
// A client checks a snapshot of every 300th tick against the server's own state
// of that tick, character for character. A stretch passes when nothing differed
// and, at its end, every client that is running is in the state the stretch
// expects, having agreed with its server within its last 40 seconds if that is
// "playing". The exit code is nonzero if any stretch failed or a program died.
import {mkdirSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {CHECK_TICKS, GAMES, checks, cook, freePort, memoryOf, options, program, start} from './harness.mjs';
import {CLEAN, createRelay} from './relay.mjs';

const given = options({build: 'build', out: 'build/soak', minutes: 30, game: 'all', seed: 1});
const build = resolve(given.build), out = resolve(given.out);
mkdirSync(out, {recursive: true});
const names = given.game === 'all' ? ['arena', 'coop', 'racing'] : given.game === 'both' ? ['arena', 'coop'] : [given.game];
for (const name of names) if (!GAMES[name]) throw new Error('--game is all, both, arena, coop or racing');

/* --- The plan --------------------------------------------------------------- */

const MILD = {...CLEAN, delay: 40, jitter: 30, loss: 5, duplicate: 2};
const HARSH = {delay: 100, jitter: 60, loss: 10, duplicate: 5, hold: 5, holdMs: 150};
const LOSSY = {...CLEAN, delay: 20, jitter: 10, loss: 25};

// An outage is at most 40% of a stretch, so that a short run (5 minutes: 23 s a stretch) still has
// time after it for the clients to be back; in the default 30 minutes nothing is shortened.
const outage = ms => Math.min(ms, Math.round(given.minutes * 60000 / 13 * 0.4));

// `at` is a fraction of the stretch. b1 is the first client, b2 the second.
const PLAN = [
  {name: 'clean', impair: CLEAN, steps: []},
  {name: 'mild', impair: MILD, steps: []},
  {name: 'leave-and-rejoin', impair: MILD, steps: [[0.1, s => s.kill('b1')], [0.13, s => s.join('b1')],
                                                   [0.2, s => s.kill('b2')], [0.4, s => s.join('b2')]]},
  {name: 'harsh', impair: HARSH, steps: []},
  {name: 'blackout-4s', impair: MILD, steps: [[0.2, s => s.relay.silence(outage(4000))], [0.45, s => s.relay.silence(outage(4000))]]},
  {name: 'vanish', impair: MILD, steps: [[0.1, s => s.kill('b1')], [0.55, s => s.join('b1')]]},
  {name: 'server-restart', impair: CLEAN, steps: [[0.15, s => s.stopServer()], [0.3, s => s.startServer()]]},
  {name: 'lossy', impair: LOSSY, steps: []},
  {name: 'blackout-8s', impair: MILD, steps: [[0.2, s => s.relay.silence(outage(8000))]]},
  {name: 'one-link-cut', impair: MILD, steps: [[0.2, s => s.relay.silence(outage(20000), 'b2')]]},
  {name: 'blackout-20s', impair: MILD, steps: [[0.2, s => s.relay.silence(outage(20000))]]},
  {name: 'restart-while-bad', impair: HARSH,
   steps: [[0.1, s => s.kill('b1')], [0.18, s => s.stopServer()], [0.3, s => s.startServer()],
           [0.45, s => s.join('b1')]]},
  {name: 'clean-end', impair: CLEAN, steps: []},
];

/* --- One game's session ------------------------------------------------------ */

const sessions = [];

async function session(name, index) {
  const game = GAMES[name], folder = join(out, name);
  mkdirSync(folder, {recursive: true});
  const pak = cook(build, folder, name);
  const relay = createRelay({seed: given.seed * 7919 + index});
  const port = await freePort();
  relay.server = port;
  const clients = name === 'arena' ? ['b1', 'b2', 'b3', 'b4'] : name === 'racing' ? ['b1', 'b2', 'b3'] : ['b1', 'b2'];
  const s = {name, relay, server: null, run: 0, serverRuns: [], bots: new Map(), mismatches: [], failures: [],
             stretches: [], memory: [], deaths: []};

  s.startServer = () => {
    const run = {number: ++s.run, states: new Map(), stats: '', lines: []};
    s.serverRuns.push(run);
    const args = ['--pak', pak, '--port', String(port), '--join', '0', '--check', String(CHECK_TICKS), '--stats', '30'];
    // The arena runs its lifecycle: matches of a minute on a rotation of its two maps, going on
    // with two players when others are away.
    if (name === 'arena') args.push('--players', String(clients.length), '--rotation', '1,2', '--time-limit', '60',
                                    '--score-limit', '99', '--results', '8', '--min-players', '2', '--join-wait', '10',
                                    '--rejoin', '6'); // a seat is held 6 s, so that a stretch of a short run can see it freed
    // The race: three seats and a computer car, a race of two minutes at most on its one track, then
    // the next, going on with two when the third is away.
    if (name === 'racing') args.push('--players', String(clients.length), '--ai', '1', '--time-limit', '120', '--grace', '15',
                                     '--results', '8', '--min-players', '2', '--join-wait', '10', '--rejoin', '6');
    const block = checks((tick, text) => run.states.set(tick, text));
    s.server = start(program(build, game.server), args, join(folder, `server-${run.number}.log`), line => {
      if (line.startsWith('stats ')) run.stats = line;
      block(line);
    });
  };
  s.stopServer = async () => {
    await s.server.stop();
    s.server = null;
  };

  s.join = async id => {
    let bot = s.bots.get(id);
    if (!bot) {
      bot = {id, client: await relay.client(id), record: null, times: 0, state: '', states: {}, pending: [],
             matched: 0, lastMatch: 0};
      s.bots.set(id, bot);
    }
    bot.state = 'starting';
    const block = checks((tick, text) => bot.pending.push({tick, text, at: Date.now(), run: s.run}));
    bot.record = start(program(build, game.bot),
      ['--pak', pak, '--port', String(bot.client.port), '--check', String(CHECK_TICKS)],
      join(folder, `${id}-${++bot.times}.log`), line => {
        const state = line.match(/^state (\S+)/)?.[1];
        if (state) {
          bot.state = state;
          bot.states[state] = (bot.states[state] ?? 0) + 1;
        }
        if (line.startsWith('alive ')) bot.alive = line;
        block(line);
      });
  };
  s.kill = async id => {
    const bot = s.bots.get(id);
    await bot.record.stop();
    bot.record = null;
  };

  // Compare what clients have written with the servers' states.
  s.compare = () => {
    for (const bot of s.bots.values()) {
      bot.pending = bot.pending.filter(check => {
        const run = s.serverRuns[check.run - 1], theirs = run.states.get(check.tick);
        if (theirs === check.text) {
          bot.matched++;
          bot.lastMatch = check.at;
          return false;
        }
        if (theirs === undefined) return Date.now() - check.at < 5000;
        // A block that crossed a restart belongs to the run before.
        if (s.serverRuns[check.run - 2]?.states.get(check.tick) === check.text) return false;
        s.mismatches.push({client: bot.id, run: check.run, tick: check.tick, client_holds: check.text, server: theirs});
        return false;
      });
    }
  };

  const counts = () => Object.fromEntries([...relay.clients.values()].map(c => [c.name, structuredClone(c.count)]));

  s.end = async () => {
    for (const bot of s.bots.values()) await bot.record?.stop();
    await s.server?.stop();
    relay.close();
  };
  sessions.push(s);
  s.startServer();
  for (const id of clients) await s.join(id);

  const seconds = given.minutes * 60 / PLAN.length;
  for (const stretch of PLAN) {
    const began = Date.now(), before = counts(), matchedBefore = [...s.bots.values()].map(b => b.matched);
    const mismatchesBefore = s.mismatches.length;
    for (const bot of s.bots.values()) bot.states = {};
    relay.impair = {...stretch.impair};
    console.log(`${new Date().toISOString().slice(11, 19)} ${name} ${stretch.name}`);
    let next = 0;
    while (Date.now() - began < seconds * 1000) {
      while (next < stretch.steps.length && Date.now() - began >= stretch.steps[next][0] * seconds * 1000)
        await stretch.steps[next++][1](s);
      await delay(250);
      s.compare();
      if (s.server?.died && !s.deaths.includes(s.server)) s.deaths.push(s.server);
      for (const bot of s.bots.values())
        if (bot.record?.died && !s.deaths.includes(bot.record)) s.deaths.push(bot.record);
    }
    const spent = (Date.now() - began) / 1000, after = counts();
    const expect = stretch.expect ?? 'playing';
    const result = {name: stretch.name, seconds: Math.round(spent), impair: stretch.impair, clients: {}, ok: true,
                    server: s.serverRuns.at(-1).stats};
    [...s.bots.values()].forEach((bot, i) => {
      const rate = way => Math.round((after[bot.id][way].bytes - (before[bot.id]?.[way].bytes ?? 0)) / spent);
      const agreed = Date.now() - bot.lastMatch < 40000;
      const ok = !bot.record || (bot.state === expect && (expect !== 'playing' || agreed));
      result.ok &&= ok;
      result.clients[bot.id] = {running: !!bot.record, state: bot.record ? bot.state : 'stopped', states: bot.states,
                                matched: bot.matched - (matchedBefore[i] ?? 0), agreed_lately: agreed, ok,
                                up_bytes_s: rate('up'), down_bytes_s: rate('down')};
    });
    result.ok &&= s.mismatches.length === mismatchesBefore;
    // What the relay did to this stretch's datagrams, both ways, all clients.
    result.relay = {};
    for (const key of ['datagrams', 'lost', 'duplicated', 'held'])
      result.relay[key] = Object.keys(after).reduce((sum, id) =>
        sum + ['up', 'down'].reduce((n, way) => n + after[id][way][key] - (before[id]?.[way][key] ?? 0), 0), 0);
    s.stretches.push(result);
    console.log(`${new Date().toISOString().slice(11, 19)} ${name} ${stretch.name} ${result.ok ? 'ok' : 'FAILED'} ` +
                Object.entries(result.clients).map(([id, c]) => `${id}=${c.state}/${c.matched}`).join(' '));
    if (!result.ok) s.failures.push(stretch.name);
  }
  s.compare();
  return s;
}

/* --- Running ----------------------------------------------------------------- */

const began = Date.now();
let sampling = false;
const sampler = setInterval(async () => {
  if (sampling) return;
  sampling = true;
  const pids = sessions.map(s => s.server?.pid).filter(Boolean);
  if (pids.length) {
    const found = await memoryOf(pids);
    for (const s of sessions) {
      const memory = s.server && found[s.server.pid];
      if (memory) s.memory.push({at: Math.round((Date.now() - began) / 1000), run: s.run, ...memory});
    }
  }
  sampling = false;
}, 20000);

let results;
try {
  results = await Promise.all(names.map((name, i) => session(name, i)));
} finally {
  clearInterval(sampler);
  for (const s of sessions) await s.end();
}

const report = {minutes: given.minutes, seed: given.seed, plan: PLAN.map(p => ({name: p.name, impair: p.impair})),
                games: {}};
let failed = false;
for (const s of results) {
  const died = s.deaths.map(d => d.died);
  failed ||= s.failures.length > 0 || s.mismatches.length > 0 || died.length > 0;
  report.games[s.name] = {stretches: s.stretches, failures: s.failures, mismatches: s.mismatches.slice(0, 5),
                          mismatch_count: s.mismatches.length, deaths: died, memory: s.memory,
                          server_runs: s.serverRuns.map(r => r.stats),
                          matched: Object.fromEntries([...s.bots.values()].map(b => [b.id, b.matched])),
                          clients_last: Object.fromEntries([...s.bots.values()].map(b => [b.id, b.alive ?? ''])),
                          relay: {largest: s.relay.largest, overflow: s.relay.overflow}};
}
writeFileSync(join(out, 'report.json'), JSON.stringify(report, null, 2));
console.log(failed ? `FAIL soak: see ${join(out, 'report.json')}` : `PASS soak: ${join(out, 'report.json')}`);
process.exit(failed ? 1 : 0);
