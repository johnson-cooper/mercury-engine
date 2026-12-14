// Generate isolated fixtures from the starter demo. Run from the repository root.
import { execFileSync } from 'node:child_process';
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [cook, demo, elf] = process.argv.slice(2);
if (!cook || !demo || !elf)
  throw new Error('Usage: node tests/emulator/cases.mjs <p2cook> <Demo dir> <game.elf>');
const scene = JSON.parse(readFileSync(join(demo, 'scenes/main.p2scene'), 'utf8'));
const components = name => scene.entities.find(e => e.name === name).components;
components('Cube').spin.degreesPerSecond = [0, 0, 0];
const root = mkdtempSync('runtime/ps2/build/cases-');
for (const name of ['missing', 'corrupt', 'still', 'near', 'alpha']) {
  const out = join(root, name);
  mkdirSync(join(out, 'scenes'), {recursive: true});
  copyFileSync(elf, join(out, 'game.elf'));
  const pak = join(out, 'GAME.PAK');
  if (name === 'missing') continue;
  if (name === 'corrupt') {
    writeFileSync(pak, 'invalid pak header\r\n');
    continue;
  }
  const project = join(out, 'project.p2proj');
  copyFileSync(join(demo, 'project.p2proj'), project);
  const test = structuredClone(scene);
  if (name === 'near') test.entities.find(e => e.name === 'Camera').components.camera.near = 4;
  if (name === 'alpha') {
    // Red first in source, blue first after cooking by layer. Overlap must be red over blue.
    for (const i of [0, 1]) {
      const quad = structuredClone(scene.entities.find(e => e.name === 'Badge'));
      quad.id = 'acd' + i + '000000000005';
      quad.name = 'layer' + i;
      quad.components.transform2d.position = [500 + 40*i, 150];
      quad.components.spriteRenderer = {
        texture: '0000000000000000', size: [80, 80], layer: 2 - i,
        color: i === 0 ? [240, 0, 0, 128] : [0, 0, 240, 128],
      };
      test.entities.push(quad);
    }
  }
  writeFileSync(join(out, 'scenes/main.p2scene'), JSON.stringify(test));
  execFileSync(cook, ['cook', project, pak], {stdio: ['ignore', 'ignore', 'inherit']});
}
console.log(root);
