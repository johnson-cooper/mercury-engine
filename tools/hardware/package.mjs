#!/usr/bin/env node
// Build and collect the physical hardware test package.
//   node tools/hardware/package.mjs [--p2cook <exe>] [--project <dir>] [--out <dir>]
// Without --project the platformer template is created. Without --p2cook the
// cooker is built with CMake (set CMAKE if the one on PATH cannot build native
// programs, such as an MSYS cmake on Windows). Needs ps2build on PATH. Nothing here runs on a
// console and nothing here claims the result works on one.
//
// The package holds one folder per sample to copy to a device, ISO images of two
// of them, the checklist and the license texts of what the ELF embeds.
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const usage = 'Usage: node tools/hardware/package.mjs [--p2cook <exe>] [--project <dir>] [--out <dir>]';
const options = {};
const args = process.argv.slice(2);
for (let i = 0; i < args.length; i += 2) {
  const name = args[i].replace(/^--/, '');
  if (!['p2cook', 'project', 'out'].includes(name) || args[i + 1] === undefined) throw new Error(usage);
  options[name] = path.resolve(args[i + 1]);
}

const run = (file, argv, cwd = root) =>
  execFileSync(file, argv, {cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'inherit'], maxBuffer: 1 << 26});
const git = (...argv) => run('git', argv).trim();
const sha256 = file => createHash('sha256').update(fs.readFileSync(file)).digest('hex');

const commit = git('rev-parse', 'HEAD');
const dirty = git('status', '--porcelain') !== '';
const stamp = new Date().toISOString().replace(/[-:]/g, '').slice(0, 13);
const id = `${commit.slice(0, 10)}${dirty ? '-dirty' : ''}-${stamp}`;
const out = options.out ?? path.join(root, 'build/hardware', id);
if (fs.existsSync(out)) throw new Error(`${out} already exists; remove it or pass another --out`);
const work = path.join(out, 'work');
fs.mkdirSync(work, {recursive: true});

let cook = options.p2cook;
if (!cook) {
  const host = path.join(root, 'build/hardware/host');
  const cmake = process.env.CMAKE ?? 'cmake';
  try {
    run(cmake, ['-S', root, '-B', host, '-DP2E_BUILD_EDITOR=OFF']);
    run(cmake, ['--build', host, '--config', 'Release', '--target', 'p2cook', '--parallel']);
  } catch (error) {
    throw new Error(`Building p2cook with "${cmake}" failed. Set CMAKE to a native cmake or pass --p2cook.`, {cause: error});
  }
  cook = ['Release/p2cook.exe', 'p2cook.exe', 'p2cook'].map(f => path.join(host, f)).find(f => fs.existsSync(f));
  if (!cook) throw new Error(`p2cook was not found under ${host}`);
}

// A project's gameplay scripts are linked into its ELF, so each set of scripts is
// built once; projects without any share the build with the empty table.
const runtime = path.join(root, 'runtime');
const builds = new Map();
const build = project => {
  const own = path.join(project, 'scripts');
  const scripted = fs.existsSync(own) && fs.readdirSync(own, {recursive: true}).some(f => f.endsWith('.c'));
  const key = scripted ? path.resolve(own) : '';
  if (builds.has(key)) return builds.get(key);
  const stage = path.join(work, `stage${builds.size}`);
  for (const [from, to] of [['common/include', 'common/include'], ['common/src', 'common/src'],
    ['ps2/ee', 'ps2/ee'], ['ps2/iop', 'ps2/iop'], ['ps2/staged.yaml', 'ps2.yaml']])
    fs.cpSync(path.join(runtime, from), path.join(stage, to), {recursive: true});
  fs.cpSync(scripted ? own : path.join(runtime, 'scripts'), path.join(stage, 'scripts'), {recursive: true});
  fs.writeFileSync(path.join(stage, 'ps2/ee/build_id.h'), `#define P2E_BUILD_ID "${id}"\n`);
  const log = path.join(out, `build${builds.size}.log`);
  const text = run('ps2build', ['build', '--toolchain', 'gcc'], stage);
  fs.writeFileSync(log, text);
  if (/\bwarning:/i.test(text)) throw new Error(`The build has warnings; see ${log}`);
  run('ps2build', ['validate', 'build/compile_commands.json'], stage);
  builds.set(key, stage);
  return stage;
};

// The platformer's theme is too short to stream. Repeated, it passes the 256 KiB
// above which the cooker streams a looping sound.
const lengthen = (file, times) => {
  const wav = fs.readFileSync(file);
  let at = 12;
  while (wav.toString('latin1', at, at + 4) !== 'data') at += 8 + wav.readUInt32LE(at + 4) + (wav.readUInt32LE(at + 4) & 1);
  const samples = wav.subarray(at + 8, at + 8 + wav.readUInt32LE(at + 4));
  const out = Buffer.concat([wav.subarray(0, at + 8), ...Array(times).fill(samples)]);
  out.writeUInt32LE(samples.length * times, at + 4);
  out.writeUInt32LE(out.length - 8, 4);
  fs.writeFileSync(file, out);
};

// One folder per sample: P2E is the platformer (or --project), P2ESTREAM the same
// with streamed music across its level change, P2E3D the first-person demo, P2EGAME the scripted sample that saves to the memory card,
// P2EBENCH/<scene> one benchmark each.
const samples = [['P2E', options.project]];
if (!options.project) samples.push(['P2ESTREAM', undefined], ['P2E3D', undefined], ['P2EGAME', undefined]);
const templates = {P2E: ['platformer', 'Platformer'], P2ESTREAM: ['platformer', 'Streaming'], P2E3D: ['firstperson', 'Relay Station'],
  P2EGAME: ['gameplay', 'Lantern Keeper']};
const files = [];
const pack = (folder, project, ...scene) => {
  const card = path.join(out, 'copy-to-device', folder);
  fs.mkdirSync(card, {recursive: true});
  const elf = path.join(card, 'game.elf');
  const pak = path.join(card, 'GAME.PAK');
  fs.copyFileSync(path.join(build(project), 'build/bin/game.elf'), elf);
  run(cook, ['cook', path.join(project, 'project.p2proj'), pak, ...scene]);
  if (folder === 'P2ESTREAM' &&
      !/, [1-9]\d* KiB of it streamed/.test(run(cook, ['budget', path.join(project, 'project.p2proj')])))
    throw new Error('The P2ESTREAM music was not streamed');
  files.push([`${folder}/game.elf`, elf], [`${folder}/GAME.PAK`, pak]);
};
for (const [folder, given] of samples) {
  let project = given;
  if (!project) {
    const [template, title] = templates[folder];
    project = path.join(work, folder.toLowerCase());
    run(cook, ['new', project, title, template]);
    if (folder === 'P2ESTREAM') lengthen(path.join(project, 'assets/theme.wav'), 5);
  }
  pack(folder, project);
  if (folder === 'P2E' || folder === 'P2ESTREAM') {
    const iso = path.join(out, 'disc', `${folder}.iso`);
    run(cook, ['export', path.join(project, 'project.p2proj'), iso, '--elf',
      path.join(out, 'copy-to-device', folder, 'game.elf')]);
    files.push([`disc/${folder}.iso`, iso]);
  }
}
if (!options.project) {
  const bench = path.join(work, 'benchmark');
  run(cook, ['new', bench, 'Benchmarks', 'benchmark']);
  for (const file of fs.readdirSync(path.join(bench, 'scenes')).filter(f => /^\d\d_/.test(f)).sort())
    pack(`P2EBENCH/${file.replace('.p2scene', '')}`, bench, `scenes/${file}`);
}

// Build the independent target from its own manifest, even for --project.
// Only the default platformer goes with it. No user code runs in diagnostics.
const diag = path.join(work, 'runtime/ps2');
for (const dir of ['common/include', 'common/src', 'ps2/diag', 'ps2/ee', 'ps2/iop', 'ps2/diag.yaml'])
  fs.cpSync(path.join(runtime, dir), path.join(work, 'runtime', dir), {recursive: true});
fs.writeFileSync(path.join(diag, 'ee/build_id.h'), `#define P2E_BUILD_ID "${id}"\n`);
const log = run('ps2build', ['build', '-c', 'diag.yaml', '--toolchain', 'gcc'], diag);
fs.writeFileSync(path.join(out, 'build-diag.log'), log);
if (/\bwarning:/i.test(log)) throw new Error('Diagnostic build has warnings, see build-diag.log');
run('ps2build', ['validate', 'build/compile_commands.json'], diag);
const target = path.join(out, 'copy-to-device/P2EDIAG');
fs.mkdirSync(target);
const project = path.join(work, 'diag-platformer');
run(cook, ['new', project, 'Diagnostic', 'platformer']);
run(cook, ['cook', path.join(project, 'project.p2proj'), path.join(target, 'GAME.PAK')]);
fs.copyFileSync(path.join(diag, 'build/bin/diag.elf'), path.join(target, 'diag.elf'));
fs.copyFileSync(path.join(diag, 'build/diag.map'), path.join(out, 'diag.map'));
for (const name of ['diag.elf', 'GAME.PAK']) files.push(['P2EDIAG/' + name, path.join(target, name)]);

// The ELF embeds PS2SDK modules and mmceman, so the package carries their texts.
const onPath = (process.env.PATH ?? '').split(path.delimiter)
  .find(folder => folder && ['ps2build.exe', 'ps2build'].some(f => fs.existsSync(path.join(folder, f))));
for (const [from, to] of [['core', 'PS2SDK-LICENSE.txt'], ['world/mmceman', 'MMCEMAN-LICENSE.txt']]) {
  const license = path.join(onPath ?? '', 'licenses', from, 'LICENSE');
  if (!onPath || !fs.existsSync(license))
    throw new Error(`License text not found beside ps2build (licenses/${from}/LICENSE); the package is incomplete`);
  fs.copyFileSync(license, path.join(out, to));
}
fs.copyFileSync(path.join(root, 'tools/hardware/CHECKLIST.md'), path.join(out, 'CHECKLIST.md'));

const modules = fs.readdirSync(path.join([...builds.values()][0], 'build/generated'))
  .filter(f => f.endsWith('_irx.c')).map(f => f.slice(0, -'_irx.c'.length));
const diagModules = fs.readdirSync(path.join(diag, 'build/generated'))
  .filter(f => f.endsWith('_irx.c')).map(f => f.slice(0, -'_irx.c'.length));
if (diagModules.some(name => !modules.includes(name))) throw new Error('Diagnostic added a game-external IRX');
fs.writeFileSync(path.join(out, 'BUILD.txt'), [
  `Build identifier: ${id} (shown in the log and on the error screen)`,
  `Source commit:    ${commit}${dirty ? ' plus uncommitted changes' : ''}`,
  `Built:            ${new Date().toISOString()} on ${process.platform}, node ${process.version}`,
  '',
  run('ps2build', ['version']).trim(),
  '',
  ...files.map(([name, file]) => `SHA-256 ${sha256(file)}  ${name} (${fs.statSync(file).size} bytes)`),
  `Embedded IOP modules: ${modules.join(', ')}`,
  `Diagnostic IOP modules: ${diagModules.join(', ')} (GCC, P2E_PROFILE=0)`,
  '',
].join('\n'));
fs.rmSync(work, {recursive: true, force: true});

const bytes = files.reduce((sum, [, file]) => sum + fs.statSync(file).size, 0);
console.log(`Hardware test package: ${out}
  For diagnostics copy P2EDIAG to USB and start mass:/P2EDIAG/diag.elf.
  Copy the game folders in ${path.join(out, 'copy-to-device')}
    to the root of a FAT32 or exFAT USB stick, then start mass:/P2E/game.elf
    or to memory card slot 1, then start mc0:/P2E/game.elf
    or to the SD card of an MMCE device, then start mmce0:/P2E/game.elf (slot 1)
    (${bytes} bytes for every folder and image; a memory card may not hold them all).
  Disc images are in ${path.join(out, 'disc')}.
  Follow CHECKLIST.md and record results with the values in BUILD.txt.`);
