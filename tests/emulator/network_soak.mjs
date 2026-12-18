// The long run of one networked game with the console's build in PCSX2
// (tests/emulator/network.mjs with P2E_NETWORK_SOAK=<minutes>). The console's
// datagrams and the scripted desktop clients' go through the impairment relay,
// by the plan of tools/netplay/soak.mjs; the console's state checks are
// compared with the server's, and its memory, frame times and late frames are
// recorded over the run.
import assert from 'node:assert/strict';
import {closeSync, existsSync, openSync, readSync, statSync, writeFileSync} from 'node:fs';
import {dirname, join} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {GAMES, checks, freePort, memoryOf, program, start} from '../../tools/netplay/harness.mjs';
import {CLEAN, createRelay} from '../../tools/netplay/relay.mjs';

const MILD = {...CLEAN, delay: 40, jitter: 30, loss: 5, duplicate: 2};
const HARSH = {delay: 100, jitter: 60, loss: 10, duplicate: 5, hold: 5, holdMs: 150};
const LOSSY = {...CLEAN, delay: 20, jitter: 10, loss: 25};

// `at` is a fraction of the stretch. b1 is the first desktop client.
const PLAN = [
  {name: 'clean', impair: CLEAN, steps: []},
  {name: 'mild', impair: MILD, steps: []},
  {name: 'leave-and-rejoin', impair: MILD, steps: [[0.1, s => s.kill('b1')], [0.35, s => s.join('b1')]]},
  {name: 'harsh', impair: HARSH, steps: []},
  {name: 'blackout-4s', impair: MILD, steps: [[0.2, s => s.silence(4000)], [0.4, s => s.silence(4000)]]},
  {name: 'vanish', impair: MILD, steps: [[0.1, s => s.kill('b1')], [0.5, s => s.join('b1')]]},
  {name: 'server-restart', impair: CLEAN, steps: [[0.15, s => s.stopServer()], [0.35, s => s.startServer()]]},
  {name: 'lossy', impair: LOSSY, steps: []},
  {name: 'blackout-8s', impair: MILD, steps: [[0.2, s => s.silence(8000)]]},
  {name: 'console-link-cut', impair: MILD, steps: [[0.2, s => s.cutConsole(20000)]]},
  {name: 'blackout-20s', impair: MILD, steps: [[0.2, s => s.silence(20000)]]},
  {name: 'restart-while-bad', impair: HARSH,
   steps: [[0.1, s => s.kill('b1')], [0.18, s => s.stopServer()], [0.3, s => s.startServer()],
           [0.4, s => s.join('b1')]]},
  {name: 'clean-end', impair: CLEAN, steps: []},
];

export async function prepareSoak({name, minutes, root, lan, pak, config, server: serverExe, emulog}) {
  const build = dirname(dirname(serverExe)); // .../build/Release/server.exe
  const game = GAMES[name], players = name === 'arena' ? 4 : 2;
  const bots = Array.from({length: players - 1}, (_, i) => `b${i + 1}`);
  const lanRelay = createRelay({address: lan, only: lan, seed: 11});
  const localRelay = createRelay({seed: 13});
  const consoleSide = await lanRelay.client('console');
  const port = await freePort();
  lanRelay.server = localRelay.server = port;

  const s = {name, server: null, runs: [], bots: new Map(), mismatches: [], stretches: [], memory: [], mem: [],
             late: [], loads: [], gone: [], sent: [], retries: 0, state: '', pending: [], matched: 0, lastMatch: 0, cost: '', work: '',
             states: {}, deaths: [], prediction: [], corrections: [], receive_gaps: []};
  let stretchName = 'boot', began = Date.now();
  const at = () => Math.round((Date.now() - began) / 1000);

  s.startServer = () => {
    const run = {number: s.runs.length + 1, states: new Map(), stats: ''};
    s.runs.push(run);
    const args = ['--pak', pak, '--port', String(port), '--join', '0', '--check', '300', '--stats', '30'];
    if (name === 'arena') args.push('--players', String(players));
    const block = checks((tick, text) => run.states.set(tick, text));
    s.server = start(serverExe, args, join(root, `soak-${name}-server-${run.number}.log`), line => {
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
      bot = {id, client: await localRelay.client(id), record: null, times: 0, state: '', matched: 0, lastMatch: 0,
             pending: [], states: {}};
      s.bots.set(id, bot);
    }
    bot.state = 'starting';
    const block = checks((tick, text) => bot.pending.push({tick, text, at: Date.now(), run: s.runs.length}));
    bot.record = start(program(build, game.bot),
      ['--pak', pak, '--port', String(bot.client.port), '--check', '300'],
      join(root, `soak-${name}-${id}-${++bot.times}.log`), line => {
        const state = line.match(/^state (\S+)/)?.[1];
        if (state) {
          bot.state = state;
          bot.states[state] = (bot.states[state] ?? 0) + 1;
        }
        block(line);
      });
  };
  s.kill = async id => {
    await s.bots.get(id).record.stop();
    s.bots.get(id).record = null;
  };
  s.silence = ms => { lanRelay.silence(ms); localRelay.silence(ms); };
  s.cutConsole = ms => lanRelay.silence(ms, 'console');

  const delivered = () => consoleSide.count.down.datagrams - consoleSide.count.down.lost;
  const passed = ms => delivered() - (s.sent.find(x => Date.now() - x.at <= ms)?.count ?? delivered());

  /* The console's log, read as it grows. */
  let offset = 0, rest = '';
  const consoleBlock = checks((tick, text) => s.pending.push({tick, text, at: Date.now(), run: s.runs.length}));
  const fields = line => Object.fromEntries([...line.matchAll(/(\w+)=(\d+)/g)].map(m => [m[1], Number(m[2])]));
  function readConsole() {
    if (!existsSync(emulog)) return;
    const size = statSync(emulog).size;
    if (size <= offset) return;
    const bytes = Buffer.alloc(Math.min(size - offset, 1 << 20)), file = openSync(emulog, 'r');
    const got = readSync(file, bytes, 0, bytes.length, offset);
    closeSync(file);
    offset += got;
    rest += bytes.subarray(0, got).toString('utf8');
    const lines = rest.split(/\r?\n/);
    rest = lines.pop();
    for (const line of lines) {
      assert.doesNotMatch(line, /P2E (ERROR|CRASH|scripts unresolved|nettest replay exceeded budget)/);
      const state = line.match(/P2E net state=(\S+)/)?.[1];
      if (state && state !== s.state) {
        s.state = state;
        s.states[state] = (s.states[state] ?? 0) + 1;
        // What the relay passed to the console while it says it heard nothing:
        // tells a silent network or server from a console that does not receive.
        if (state === 'server-gone')
          s.gone.push({at: at(), utc_ms: Date.now(), stretch: stretchName,
                       relay_passed_in_last_3s: passed(3000), ...fields(line)});
      }
      const check = line.match(/(?:final tick|actor \d|vars|items|quests|equipped|dialogue|entities) .*/)?.[0];
      if (check) consoleBlock(check.trimEnd());
      if (line.includes('P2E nettest retry')) s.retries++;
      if (line.includes('P2E nettest late')) s.late.push({at: at(), stretch: stretchName, line: line.slice(line.indexOf('P2E'))});
      if (line.includes('P2E nettest load')) s.loads.push(line.slice(line.indexOf('P2E')));
      if (line.includes('P2E nettest cost=running')) s.cost = line.slice(line.indexOf('P2E'));
      if (line.includes('P2E nettest work=running')) s.work = line.slice(line.indexOf('P2E'));
      if (line.includes('P2E nettest window ')) s.prediction.push({at: at(), stretch: stretchName, ...fields(line)});
      if (line.includes('P2E nettest predicted '))
        s.corrections.push({at: at(), stretch: stretchName, attempt: s.attempt, ...fields(line)});
      if (line.includes('P2E nettest receive_gap '))
        s.receive_gaps.push({at: at(), utc_ms: Date.now(), stretch: stretchName, ...fields(line)});
      if (state) s.attempt = fields(line).attempt;
      if (/P2E mem /.test(line)) s.mem.push({at: at(), stretch: stretchName, ...fields(line)});
    }
  }
  function compare() {
    for (const who of [s, ...s.bots.values()]) {
      who.pending = who.pending.filter(check => {
        const theirs = s.runs[check.run - 1].states.get(check.tick);
        if (theirs === check.text) {
          who.matched++;
          who.lastMatch = check.at;
          return false;
        }
        if (theirs === undefined) return Date.now() - check.at < 8000;
        if (s.runs[check.run - 2]?.states.get(check.tick) === check.text) return false;
        s.mismatches.push({client: who === s ? 'console' : who.id, run: check.run, tick: check.tick,
                           holds: check.text, server: theirs});
        return false;
      });
    }
  }
  async function watch(until) {
    let sampled = 0;
    while (!until()) {
      await delay(250);
      s.sent.push({at: Date.now(), count: delivered()});
      if (s.sent.length > 40) s.sent.shift();
      readConsole();
      compare();
      if (s.server?.died) assert.fail(`the server died: ${s.server.died}`);
      for (const bot of s.bots.values()) if (bot.record?.died) assert.fail(`${bot.id} died: ${bot.record.died}`);
      if (s.server && Date.now() - sampled > 30000) {
        sampled = Date.now();
        const pid = s.server.pid, found = (await memoryOf([pid]))[pid];
        if (found) s.memory.push({at: at(), run: s.runs.length, ...found});
      }
    }
  }

  const configure = () => {
    writeFileSync(config, `server=${lan}\r\nport=${consoleSide.port}\r\nip=dhcp\r\n`);
    s.startServer();
  };

  const body = async () => {
    const boot = Date.now() + 150000;
    // The console sits first, so that in the co-op game it picks.
    // A snapshot may already have arrived by the first read of the console log.
    const joined = () => s.state === 'waiting' || s.state === 'playing';
    await watch(() => joined() || Date.now() > boot);
    assert(joined(), 'the console did not join');
    for (const id of bots) await s.join(id);
    await watch(() => s.state === 'playing' || Date.now() > boot);
    assert.equal(s.state, 'playing', 'the match did not start');

    const seconds = minutes * 60 / PLAN.length;
    began = Date.now();
    for (const stretch of PLAN) {
      stretchName = stretch.name;
      const from = Date.now(), matched = s.matched, late = s.late.length, mismatched = s.mismatches.length;
      s.states = {};
      for (const bot of s.bots.values()) bot.states = {};
      lanRelay.impair = {...stretch.impair};
      localRelay.impair = {...stretch.impair};
      console.log(`${new Date().toISOString().slice(11, 19)} soak ${name} ${stretch.name}`);
      let next = 0;
      await watch(() => Date.now() - from >= seconds * 1000 ||
                        (next < stretch.steps.length && Date.now() - from >= stretch.steps[next][0] * seconds * 1000 &&
                         (stretch.steps[next++][1](s), false)));
      const result = {name: stretch.name, console: s.state, states: s.states, matched: s.matched - matched,
                      late: s.late.length - late, server: s.runs.at(-1).stats,
                      bots: Object.fromEntries([...s.bots.values()].map(b => [b.id, b.state])),
                      bot_states: Object.fromEntries([...s.bots.values()].map(b => [b.id, b.states]))};
      result.ok = s.state === 'playing' && Date.now() - s.lastMatch < 60000 && s.mismatches.length === mismatched &&
                  [...s.bots.values()].every(b => !b.record || (b.state === 'playing' && Date.now() - b.lastMatch < 40000));
      s.stretches.push(result);
      console.log(`${new Date().toISOString().slice(11, 19)} soak ${name} ${stretch.name} ` +
                  `${result.ok ? 'ok' : 'FAILED'} console=${s.state}/${result.matched} late=${result.late}`);
      writeReport();
    }
    return writeReport();
  };

  function writeReport() {
    const report = {
      game: name, minutes, stretches: s.stretches, matched: s.matched, mismatch_count: s.mismatches.length,
      mismatches: s.mismatches.slice(0, 5), retries: s.retries, late: s.late.slice(0, 100), late_count: s.late.length,
      server_gone: s.gone, loads: s.loads.length, load_lines: s.loads.slice(-10), cost: s.cost, work: s.work, console_memory: s.mem,
      prediction: s.prediction, corrections: s.corrections,
      receive_gaps: s.receive_gaps,
      server_memory: s.memory, server_runs: s.runs.map(r => r.stats),
      relay: {console: consoleSide.count, largest: lanRelay.largest, overflow: lanRelay.overflow},
    };
    writeFileSync(join(root, `soak-${name}.json`), JSON.stringify(report, null, 2));
    return {failed: s.stretches.filter(x => !x.ok).map(x => x.name), mismatches: report.mismatch_count,
            late: report.late_count, work: s.work, cost: s.cost, report: join(root, `soak-${name}.json`)};
  }

  const close = async () => {
    for (const bot of s.bots.values()) await bot.record?.stop();
    await s.server?.stop();
    lanRelay.close();
    localRelay.close();
  };
  return {configure, body, close};
}
