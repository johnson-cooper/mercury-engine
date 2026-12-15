// node tests/emulator/dma_fault.mjs <p2cook>
import assert from 'node:assert/strict';
import {readFileSync, writeFileSync} from 'node:fs';
import {prepare, run} from './diagnostics.mjs';

const game = prepare('dma', ['dma_fault.c'],
  ['renderer_frame', 'dma_channel_wait', 'dma_channel_send_chain', 'mesh_draw']);
const pak = readFileSync(game.pak);
const inject = async name => {
  pak.write(name[0], 32);
  writeFileSync(game.pak, pak);
  return run(game, name, /P2E ERROR/, 30);
};
const gif = await inject('GIF');
const vif = await inject('VIF1');
assert.match(gif, /P2E injected DMA wait failure kicks=0[\s\S]*P2E ERROR GIF DMA timeout/);
assert.match(vif, /P2E injected DMA wait failure kicks=1[\s\S]*P2E ERROR VIF1 DMA timeout/);
assert.match(vif, /P2E blocked space=1 data=1/);
assert.match(vif, /P2E active unchanged=1/);
for (const text of [gif, vif]) assert.doesNotMatch(text, /P2E (illegal|CRASH|heartbeat)/);
console.log('PASS GIF flush aborts mesh submission and VIF1 timeout preserves the active segment');
