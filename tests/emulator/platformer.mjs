// Build a separate replay ELF and a same-scene restart variant. Never launch PCSX2 here.
import { execFileSync } from 'node:child_process';
import { copyFileSync, cpSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [cook, project, elf] = process.argv.slice(2);
if (!cook || !project || !elf)
  throw new Error('Usage: node tests/emulator/platformer.mjs <p2cook> <fresh platformer directory> <game.elf>');
const root = mkdtempSync('runtime/ps2/build/replay-');
const stage = join(root, 'stage');
mkdirSync(join(stage, 'ps2'), {recursive: true});
cpSync('runtime/common', join(stage, 'common'), {recursive: true});
cpSync('runtime/ps2/ee', join(stage, 'ps2/ee'), {recursive: true});
cpSync('runtime/ps2/iop', join(stage, 'ps2/iop'), {recursive: true});
copyFileSync('tests/emulator/replay.c', join(stage, 'ps2/ee/replay.c'));
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
if (!yaml.includes('ldflags: [')) throw new Error('Update replay linker flags for the current template');
writeFileSync(join(stage, 'ps2.yaml'), yaml.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update", '));
execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, stdio: ['ignore', 2, 2]});

const restart = join(root, 'restart');
mkdirSync(join(restart, 'scenes'), {recursive: true});
cpSync(join(project, 'assets'), join(restart, 'assets'), {recursive: true});
copyFileSync(join(project, 'project.p2proj'), join(restart, 'project.p2proj'));
const scene = JSON.parse(readFileSync(join(project, 'scenes/main.p2scene'), 'utf8'));
scene.entities.find(e => e.name === 'Goal').components.trigger.scene = '';
writeFileSync(join(restart, 'scenes/main.p2scene'), JSON.stringify(scene));
for (const name of ['roundtrip', 'restart']) {
  const out = join(root, name);
  mkdirSync(out, {recursive: true});
  copyFileSync(join(stage, 'build/bin/game.elf'), join(out, 'game.elf'));
  const source = name === 'restart' ? restart : project;
  execFileSync(cook, ['cook', join(source, 'project.p2proj'), join(out, 'GAME.PAK')], {stdio: ['ignore', 2, 2]});
}
// Fill the canvas with 4,480 tiles to cross multiple 4,096-QW DMA packets.
const dense = join(root, 'dense');
mkdirSync(join(dense, 'scenes'), {recursive: true});
copyFileSync(elf, join(dense, 'game.elf'));
copyFileSync(join(project, 'project.p2proj'), join(dense, 'project.p2proj'));
cpSync(join(project, 'assets'), join(dense, 'assets'), {recursive: true});
scene.entities = scene.entities.filter(e => e.name === 'Level');
const map = scene.entities[0].components.tilemap;
map.tileSize = [8, 8];
map.size = [80, 56];
map.cells = Array.from({length: 56}, () => Array(80).fill('3').join(' '));
writeFileSync(join(dense, 'scenes/main.p2scene'), JSON.stringify(scene));
execFileSync(cook, ['cook', join(dense, 'project.p2proj'), join(dense, 'GAME.PAK')], {stdio: ['ignore', 2, 2]});
// Mirrored, rotated, fractional and canvas-crossing sprites over an offset
// tilemap. Nothing moves or animates, so the desktop Game view is a reference.
const transforms = join(root, 'transforms');
mkdirSync(join(transforms, 'scenes'), {recursive: true});
copyFileSync(elf, join(transforms, 'game.elf'));
copyFileSync(join(project, 'project.p2proj'), join(transforms, 'project.p2proj'));
cpSync(join(project, 'assets'), join(transforms, 'assets'), {recursive: true});
const source = JSON.parse(readFileSync(join(project, 'scenes/main.p2scene'), 'utf8'));
const named = name => source.entities.find(e => e.name === name);
const level = structuredClone(named('Level'));
level.components.transform2d.position = [-40.4, 0.6];
const sheet = named('Player').components.spriteRenderer.texture; // 8 asymmetric frames
const flag = named('Goal').components.spriteRenderer.texture;
let id = 0;
const sprite = (texture, size, position, rotation = 0, scale = [1, 1]) => ({
  id: 'facade' + String(++id).padStart(10, '0'), name: 'Sprite ' + id,
  components: {
    transform2d: {position, rotation, scale},
    spriteRenderer: {texture, size, color: [255, 255, 255, 255], layer: id},
  },
});
source.entities = [level,
  sprite(sheet, [256, 32], [160.25, 90.75]),
  sprite(sheet, [256, 32], [470.5, 90.5], 0, [-1, 1]),
  sprite(sheet, [256, 32], [160, 160], 0, [1, -1]),
  sprite(sheet, [256, 32], [470.3, 160.7], 30),
  sprite(sheet, [256, 32], [170, 270], 30, [-1, 1]),
  sprite(flag, [32, 64], [0.3, 220.6]),
  sprite(flag, [32, 64], [639.7, 220.2], 0, [-1, 1]),
  sprite(flag, [64, 128], [4, 4], 45),
  sprite(flag, [64, 128], [636, 6], -45),
  sprite(flag, [64, 128], [320, 446], 70),
];
writeFileSync(join(transforms, 'scenes/main.p2scene'), JSON.stringify(source));
execFileSync(cook, ['cook', join(transforms, 'project.p2proj'), join(transforms, 'GAME.PAK')], {stdio: ['ignore', 2, 2]});
console.log(root);
