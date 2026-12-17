// A UDP relay that makes a bad network between netplay clients and a server:
// delay, jitter (which reorders), loss, duplication, held-back datagrams and
// silence. Used by the long runs on this computer; nothing in it is for use
// between computers.
//
// Each named client has its own front port, so one client's link can be cut
// alone. Behind it every source port gets its own socket to the server, which
// therefore sees a new peer when a client tries again from a new port.
import {createSocket} from 'node:dgram';
import {once} from 'node:events';

export const CLEAN = {delay: 0, jitter: 0, loss: 0, duplicate: 0, hold: 0, holdMs: 0};

const FLOWS = 64;    // per client; the oldest is closed for a newer one
const IN_AIR = 4096; // datagrams waiting out their delay; more are dropped
const SAMPLES = 64;  // real datagrams of each direction kept for the hostile run

export function createRelay({address = '127.0.0.1', only = null, seed = 1} = {}) {
  let state = (seed >>> 0) || 1;
  const chance = () => { // xorshift, 0 to 1
    state ^= state << 13; state >>>= 0;
    state ^= state >>> 17;
    state ^= state << 5; state >>>= 0;
    return state / 4294967296;
  };
  const relay = {
    server: 0, impair: {...CLEAN}, silentUntil: 0, clients: new Map(), inAir: 0, overflow: 0, largest: 0,
    samples: {up: [], down: []},
  };

  // One datagram on its way; `send` is called for each copy that arrives.
  function carry(client, way, bytes, send) {
    const count = client.count[way];
    count.datagrams++;
    count.bytes += bytes.length;
    relay.largest = Math.max(relay.largest, bytes.length);
    const kept = relay.samples[way];
    if (kept.length < SAMPLES) kept.push(Buffer.from(bytes));
    else if (chance() < 0.02) kept[Math.floor(chance() * SAMPLES)] = Buffer.from(bytes);
    const now = Date.now(), how = client.impair ?? relay.impair;
    if (now < relay.silentUntil || now < client.silentUntil || chance() * 100 < how.loss) {
      count.lost++;
      return;
    }
    const copies = chance() * 100 < how.duplicate ? 2 : 1;
    if (copies > 1) count.duplicated++;
    for (let i = 0; i < copies; i++) {
      let ms = how.delay + chance() * how.jitter;
      if (chance() * 100 < how.hold) {
        ms += how.holdMs;
        count.held++;
      }
      if (ms < 1) send();
      else if (relay.inAir >= IN_AIR) relay.overflow++;
      else {
        relay.inAir++;
        setTimeout(() => {
          relay.inAir--;
          try { send(); } catch { /* the sockets are closing */ }
        }, ms);
      }
    }
  }

  relay.client = async name => {
    const counter = () => ({datagrams: 0, bytes: 0, lost: 0, duplicated: 0, held: 0});
    const client = {name, front: createSocket('udp4'), flows: new Map(), silentUntil: 0, impair: null,
                    last: null, count: {up: counter(), down: counter()}};
    client.front.on('error', () => {});
    client.front.on('message', (bytes, peer) => {
      if ((only && peer.address !== only) || !relay.server) return;
      const key = `${peer.address}:${peer.port}`;
      let flow = client.flows.get(key);
      if (!flow) {
        if (client.flows.size >= FLOWS) {
          const [oldest, socket] = client.flows.entries().next().value;
          client.flows.delete(oldest);
          socket.close();
        }
        flow = createSocket('udp4');
        flow.on('error', () => {}); // a server that is not there
        flow.on('message', reply => carry(client, 'down', reply,
          () => client.front.send(reply, peer.port, peer.address)));
        client.flows.set(key, flow);
      }
      client.last = flow;
      carry(client, 'up', bytes, () => relay.server && flow.send(bytes, relay.server, '127.0.0.1'));
    });
    client.front.bind(0, address);
    await once(client.front, 'listening');
    client.port = client.front.address().port;
    relay.clients.set(name, client);
    return client;
  };

  // Nothing passes, either way, for everyone or for one client.
  relay.silence = (ms, name) => {
    if (name) relay.clients.get(name).silentUntil = Date.now() + ms;
    else relay.silentUntil = Date.now() + ms;
  };

  relay.close = () => {
    for (const client of relay.clients.values()) {
      client.front.close();
      for (const flow of client.flows.values()) flow.close();
      client.flows.clear();
    }
    relay.clients.clear();
  };
  return relay;
}
