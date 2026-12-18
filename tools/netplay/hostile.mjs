// Malformed and hostile traffic at this script's own servers on 127.0.0.1,
// while scripted players play. It sends to nothing else.
//
//   node tools/netplay/hostile.mjs [--build build] [--out <new folder>]
//       [--servers <build folder of the servers, if another, e.g. an ASan one>]
//       [--game all|both|arena|coop|racing] [--seed 1] [--rate 4000]   (both: arena and coop)
//
// Phases: junk, copies and HELLOs from many ports; a free seat taken by an
// honest client while that goes on; replays and truncated copies from the
// players' own ports; a hostile player that joins properly and then lies; the
// server restarted while datagrams of the old run keep arriving; and, last, a
// forger using a player's own port and session, which the protocol does not
// defend against: that player must be able to come back.
//
// Passes if no program died, the server kept its tick rate and its memory, the
// honest client got in, no state check differed and every player is playing at
// the end. --rate is datagrams a second.
import {createSocket} from 'node:dgram';
import {once} from 'node:events';
import {mkdirSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {CHECK_TICKS, GAMES, checks, cook, freePort, memoryOf, options, program, start} from './harness.mjs';
import {createRelay} from './relay.mjs';

const given = options({build: 'build', out: 'build/hostile', servers: '', game: 'all', seed: 1, rate: 4000});
const build = resolve(given.build), out = resolve(given.out), servers = resolve(given.servers || given.build);
mkdirSync(out, {recursive: true});
const names = given.game === 'all' ? ['arena', 'coop', 'racing'] : given.game === 'both' ? ['arena', 'coop'] : [given.game];
for (const name of names) if (!GAMES[name]) throw new Error('--game is all, both, arena, coop or racing');

/* --- Datagrams -------------------------------------------------------------- */

const KIND = {hello: 1, welcome: 2, reject: 3, ackOnly: 4, ready: 5, input: 6};
const HEADER = 28;
let state = (given.seed >>> 0) || 1;
const random = n => { // 0 to n - 1
  state ^= state << 13; state >>>= 0;
  state ^= state >>> 17;
  state ^= state << 5; state >>>= 0;
  return state % n;
};
const noise = length => Buffer.from(Array.from({length}, () => random(256)));

function header(kind, {session = 0, sequence = 0, ack = null, body = 0}) {
  const data = Buffer.alloc(HEADER + body);
  data.write('MERC');
  data[4] = 2;
  data[6] = kind;
  data[7] = ack === null ? 0 : 1;
  data.writeUInt32LE(session >>> 0, 8);
  data.writeUInt32LE(sequence >>> 0, 12);
  if (ack !== null) {
    data.writeUInt32LE(ack >>> 0, 16);
    data.writeUInt32LE(random(0xffffffff), 20);
  }
  data.writeUInt16LE(body, 24);
  return data;
}

// A well formed INPUT with whatever session, sequence and tick are asked for.
function input({session, sequence, ack = null, tick}) {
  const data = header(KIND.input, {session, sequence, ack, body: 48});
  data.writeUInt32LE(tick >>> 0, HEADER);
  data[HEADER + 4] = 1 + random(4);
  data[HEADER + 5] = random(256);
  for (let i = 0; i < data[HEADER + 4]; i++) {
    const at = HEADER + 8 + i * 10;
    data.writeUInt16LE(random(0x10000) & 0xfcf9, at);
    for (let k = 1; k < 5; k++) data.writeInt16LE(random(65535) - 32767, at + k * 2);
  }
  return data;
}

const sequences = () => [random(64), 0x7fffffff, 0x80000000, 0xffffffff, random(0xffffffff)][random(5)];

// One hostile datagram for the direct sockets, made from what real ones look like.
function hostile(samples, content, sessions) {
  const real = () => samples[random(samples.length)] ?? content;
  const known = () => sessions[random(sessions.length)] ?? 1;
  switch (random(12)) {
  case 0: return noise(random(64));
  case 1: return noise(1 + random(1400));
  case 2: return noise(1201 + random(4000));                       // oversized
  case 3: return Buffer.concat([real(), noise(1 + random(1200))]); // real with a tail
  case 4: { const d = real(); return d.subarray(0, random(d.length)); }
  case 5: { // damaged
    const d = Buffer.from(real());
    for (let n = 1 + random(6); n; n--) d[random(d.length)] ^= 1 << random(8);
    return d;
  }
  case 6: { // a real header over a noise body
    const body = random(600), d = header(1 + random(12), {session: random(2) ? known() : random(0xffffffff),
      sequence: sequences(), ack: random(2) ? sequences() : null, body});
    noise(body).copy(d, HEADER);
    return d;
  }
  case 7: return real(); // a replay from another port
  case 8: return input({session: known() + (random(3) - 1), sequence: sequences(), ack: sequences(),
                        tick: random(0xffffffff)});
  case 9: return header(random(2) ? KIND.ready : KIND.ackOnly,
    {session: random(2) ? (0x80000000 | random(0x7fffffff)) : known(), sequence: sequences(), ack: random(8)});
  default: { // HELLO with the right content and a new nonce, or nearly
    const d = Buffer.from(content);
    d.writeUInt32LE(random(0xffffffff) || 1, HEADER);
    if (!random(8)) d[HEADER + 8] ^= 1;       // other content
    if (!random(8)) d[4] = 1;                  // version 1
    return d;
  }
  }
}

/* --- One game --------------------------------------------------------------- */

async function attack(name, index) {
  const game = GAMES[name], folder = join(out, name);
  mkdirSync(folder, {recursive: true});
  const pak = cook(build, folder, name);
  const relay = createRelay({seed: given.seed * 104729 + index});
  const port = await freePort();
  relay.server = port;
  const ids = name === 'coop' ? ['b1', 'b2'] : ['b1', 'b2', 'b3'];
  const r = {name, phases: [], mismatches: 0, memory: [], deaths: [], sent: 0, failures: []};
  const bots = new Map(), runs = [];
  let server = null, ran = 0;

  const startServer = () => {
    const run = {states: new Map(), tick: 0, stats: []};
    runs.push(run);
    const args = ['--pak', pak, '--port', String(port), '--join', '0', '--check', String(CHECK_TICKS), '--stats', '5'];
    if (name !== 'coop') args.push('--players', String(ids.length));
    if (name === 'racing') args.push('--ai', '1'); // three people and a computer car
    const block = checks((tick, text) => run.states.set(tick, text));
    server = start(program(servers, game.server), args, join(folder, `server-${runs.length}.log`), line => {
      const stats = line.match(/^stats tick (\d+) seated (\d+)/);
      if (stats) run.stats.push({at: Date.now(), tick: Number(stats[1]), line});
      // Sanitizer reports and the like must not scroll past unseen.
      if (/Sanitizer|ERROR|runtime error/i.test(line)) r.failures.push(`server said: ${line}`);
      block(line);
    });
  };
  const join_ = async id => {
    let bot = bots.get(id);
    if (!bot) {
      bot = {id, client: await relay.client(id), record: null, times: 0, state: '', changes: [], pending: [],
             matched: 0, lastMatch: 0};
      bots.set(id, bot);
    }
    bot.state = 'starting';
    const block = checks((tick, text) => bot.pending.push({tick, text, at: Date.now(), run: runs.length}));
    bot.record = start(program(build, game.bot),
      ['--pak', pak, '--port', String(bot.client.port), '--check', String(CHECK_TICKS)],
      join(folder, `${id}-${++bot.times}.log`), line => {
        const to = line.match(/^state (\S+)/)?.[1];
        if (to) {
          bot.state = to;
          bot.changes.push({at: Date.now(), to});
        }
        block(line);
      });
  };
  const kill = async id => {
    await bots.get(id).record.stop();
    bots.get(id).record = null;
  };
  const compare = () => {
    for (const bot of bots.values())
      bot.pending = bot.pending.filter(check => {
        const theirs = runs[check.run - 1].states.get(check.tick);
        if (theirs === check.text) {
          bot.matched++;
          bot.lastMatch = check.at;
          return false;
        }
        if (theirs === undefined) return Date.now() - check.at < 5000;
        if (runs[check.run - 2]?.states.get(check.tick) === check.text) return false;
        r.mismatches++;
        writeFileSync(join(folder, `mismatch-${r.mismatches}.txt`), `${check.text}\n--- server\n${theirs}\n`);
        return false;
      });
    if (server?.died && !r.deaths.includes(server.died)) r.deaths.push(server.died);
    for (const bot of bots.values())
      if (bot.record?.died && !r.deaths.includes(bot.record.died)) r.deaths.push(bot.record.died);
  };
  const expect = (what, ok) => { if (!ok) r.failures.push(what); };
  const until = async (seconds, done) => {
    const deadline = Date.now() + seconds * 1000;
    while (!done()) {
      if (Date.now() > deadline) return false;
      await delay(100);
      compare();
    }
    return true;
  };
  const playing = list => () => list.every(id => bots.get(id).state === 'playing');
  const memory = async phase => {
    const found = (await memoryOf([server.pid]))[server.pid];
    if (found) r.memory.push({phase, run: runs.length, ...found});
  };

  // Hostile sockets: many ports, renewed as they go.
  const sockets = [];
  const open = () => {
    const socket = createSocket('udp4');
    socket.on('error', () => {});
    socket.on('message', () => {});
    socket.bind(0, '127.0.0.1');
    return socket;
  };
  for (let i = 0; i < 128; i++) sockets.push(open());
  // A real HELLO, kept from the start: the relay's samples move on.
  let greeting = null;
  const content = () => greeting ??= relay.samples.up.find(d => d[6] === KIND.hello);
  const sessions = () => relay.samples.up.filter(d => d.length >= HEADER && d[6] !== KIND.hello)
    .map(d => d.readUInt32LE(8));
  let old = []; // datagrams of the run before

  // What goes on while a phase runs: called every 10 ms with a share of the rate.
  let flood = null, renewed = 0;
  const pump = setInterval(() => {
    if (!flood || !content()) return;
    const share = Math.ceil(given.rate / 100);
    for (let i = 0; i < share; i++) {
      flood();
      r.sent++;
    }
    if (++renewed % 5 === 0) { // a new port twenty times a second
      const at = random(sockets.length);
      sockets[at].close();
      sockets[at] = open();
    }
  }, 10);
  const send = data => sockets[random(sockets.length)].send(data, port, '127.0.0.1', () => {});
  const direct = () => send(random(3) || !old.length ? hostile(relay.samples.up.concat(relay.samples.down), content(),
    sessions()) : old[random(old.length)]);
  // Exactly what a player sent, or a part of it, from that player's own port.
  const fromPlayers = () => {
    const playing_ = [...relay.clients.values()].filter(c => c.last);
    if (!random(2) || !playing_.length || !relay.samples.up.length) return direct();
    let data = relay.samples.up[random(relay.samples.up.length)];
    if (random(2)) data = data.subarray(0, random(data.length));
    playing_[random(playing_.length)].last.send(data, port, '127.0.0.1', () => {});
  };

  const phase = async (title, work) => {
    const record = {title, from: Date.now(), sent: r.sent,
                    matched: [...bots.values()].reduce((n, b) => n + b.matched, 0)};
    const changes = new Map([...bots.values()].map(b => [b.id, b.changes.length]));
    console.log(`${new Date().toISOString().slice(11, 19)} ${name} ${title}`);
    await work();
    compare();
    flood = null;
    const run = runs.at(-1), stats = run.stats.filter(s => s.at >= record.from);
    if (stats.length > 1)
      record.ticks_per_second = Math.round((stats.at(-1).tick - stats[0].tick) * 1000 / (stats.at(-1).at - stats[0].at));
    record.seconds = Math.round((Date.now() - record.from) / 1000);
    record.sent = r.sent - record.sent;
    record.matched = [...bots.values()].reduce((n, b) => n + b.matched, 0) - record.matched;
    record.changes = Object.fromEntries([...bots.values()].map(b =>
      [b.id, b.changes.slice(changes.get(b.id) ?? 0).map(c => c.to).join(' ')]).filter(([, v]) => v));
    record.stats = stats.at(-1)?.line;
    delete record.from;
    r.phases.push(record);
    await memory(title);
  };

  try {
    startServer();
    for (const id of ids) await join_(id);
    expect('the players did not start', await until(30, playing(ids)));
    expect('no HELLO was seen', content());
    await phase('clean', () => delay(12000));

    await phase('junk and HELLOs from many ports', async () => {
      flood = direct;
      await until(40, () => false);
      expect('a seated player lost the server to junk', playing(ids)());
    });

    await phase('an honest client takes a free seat during it', async () => {
      flood = direct;
      await kill(ids.at(-1));
      await until(name !== 'coop' ? 18 : 8, () => false); // the server frees the seat
      const from = Date.now();
      await join_(ids.at(-1));
      const got = await until(30, playing(ids));
      expect('an honest client could not join a free seat during the flood', got);
      r.join_ms = got ? Date.now() - from : null;
      await until(12, () => false);
    });

    await phase('replays and truncated copies from the players\' ports', async () => {
      flood = fromPlayers;
      await until(30, () => false);
      expect('a seated player lost the server to replays', playing(ids)());
    });

    await phase('a hostile player that joins properly', async () => {
      await kill(ids.at(-1));
      await until(name !== 'coop' ? 17 : 7, () => false);
      const socket = open();
      await once(socket, 'listening');
      let session = 0, sequence = 1;
      socket.on('message', d => { if (d.length >= HEADER && d[6] === KIND.welcome) session = d.readUInt32LE(8); });
      const hello = Buffer.from(content());
      hello.writeUInt32LE(0x51515151, HEADER);
      socket.send(hello, port, '127.0.0.1');
      await until(3, () => session);
      expect('the hostile player was not welcomed', session);
      socket.send(header(KIND.ready, {session, sequence: 0}), port, '127.0.0.1');
      flood = () => {
        sequence = (sequence + [1, 1, 1, 33, 100000, 0x3fffffff, 0][random(7)]) >>> 0;
        const data = random(5) ? input({session, sequence, ack: random(2) ? sequences() : null,
          tick: [random(100), 0xffffffff, random(0xffffffff)][random(3)]}) : header(random(2) ? KIND.ready :
          KIND.ackOnly, {session, sequence, ack: random(64)});
        socket.send(data, port, '127.0.0.1', () => {});
      };
      await until(20, () => false);
      flood = null;
      socket.close();
      expect('the other players lost the server to a hostile player', playing(ids.slice(0, -1))());
      await until(name !== 'coop' ? 17 : 7, () => false);
      await join_(ids.at(-1));
      expect('the client did not get the hostile player\'s seat back', await until(30, playing(ids)));
    });

    await phase('the server restarted, the old run\'s datagrams still arriving', async () => {
      old = relay.samples.up.concat(relay.samples.down).map(d => Buffer.from(d));
      flood = direct;
      await server.stop();
      await delay(4000);
      startServer();
      expect('the players did not come back after the restart', await until(60, playing(ids)));
      await until(15, () => false);
      old = [];
    });

    await phase('a forger on a player\'s own port and session', async () => {
      const victim = bots.get(ids[0]);
      const real = relay.samples.up.filter(d => d[6] === KIND.input);
      // The newest sample of this player's session is the last kept from its port.
      let session = 0;
      const watch = d => { if (d.length >= HEADER && d[6] === KIND.input) session = d.readUInt32LE(8); };
      victim.client.front.on('message', watch);
      await until(3, () => session);
      victim.client.front.off('message', watch);
      expect('nothing to forge with', session && real.length);
      victim.client.last.send(input({session, sequence: 0x40000000, tick: 0}), port, '127.0.0.1');
      const lost = await until(30, () => victim.state !== 'playing');
      r.forger_froze_the_player = lost;
      expect('the forged player did not come back', await until(60, playing(ids)));
      expect('the others lost the server to the forger', playing(ids.slice(1))());
    });

    await phase('quiet', () => until(20, () => false));
    for (const bot of bots.values())
      expect(`${bot.id} did not agree with the server at the end`, Date.now() - bot.lastMatch < 15000);
  } finally {
    clearInterval(pump);
    await delay(100);
    for (const socket of sockets) socket.close();
    for (const bot of bots.values()) await bot.record?.stop();
    await server?.stop();
    relay.close();
  }
  expect(`${r.mismatches} state checks differed`, !r.mismatches);
  for (const died of r.deaths) r.failures.push(`died: ${died}`);
  for (const p of r.phases)
    expect(`the server ran at ${p.ticks_per_second} ticks a second in "${p.title}"`,
           p.ticks_per_second === undefined || p.title.includes('restart') || p.ticks_per_second >= 57);
  // A sanitizer holds freed memory back, so growth means nothing there.
  const own = r.memory.filter(m => m.run === 1).map(m => m.own);
  if (own.length > 1 && !given.servers)
    expect(`the server grew by ${own.at(-1) - own[0]} bytes`, own.at(-1) - own[0] < 512 * 1024);
  return r;
}

const results = (await Promise.allSettled(names.map(attack))).map((settled, i) =>
  settled.value ?? {name: names[i], failures: [`stopped: ${settled.reason?.stack ?? settled.reason}`]});
const failures = results.flatMap(r => r.failures.map(f => `${r.name}: ${f}`));
writeFileSync(join(out, 'report.json'), JSON.stringify({rate: given.rate, seed: given.seed, results}, null, 2));
for (const f of failures.slice(0, 20)) console.log(f);
console.log(failures.length ? `FAIL hostile: ${join(out, 'report.json')}` : `PASS hostile: ${join(out, 'report.json')}`);
process.exit(failures.length ? 1 : 0);
