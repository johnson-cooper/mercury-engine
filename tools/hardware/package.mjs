#!/usr/bin/env node
// Build and collect the physical hardware test package.
//   node tools/hardware/package.mjs [--p2cook <exe>] [--project <dir>] [--out <dir>]
// Without --project the platformer template is created. Without --p2cook the
// cooker is built with CMake (set CMAKE if the one on PATH cannot build native
// programs, such as an MSYS cmake on Windows). Needs ps2build on PATH. Nothing here runs on a
// console and nothing here claims the result works on one.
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

// One folder per sample: P2E is the platformer (or --project), P2E3D the
// first-person demo, P2EGAME the scripted sample that saves to the memory card,
// P2EBENCH/<scene> one benchmark each.
const samples = [['P2E', options.project]];
if (!options.project) samples.push(['P2E3D', undefined], ['P2EGAME', undefined]);
const templates = {P2E: ['platformer', 'Platformer'], P2E3D: ['firstperson', 'Relay Station'],
  P2EGAME: ['gameplay', 'Lantern Keeper']};
const files = [];
const pack = (folder, project, ...scene) => {
  const card = path.join(out, 'copy-to-device', folder);
  fs.mkdirSync(card, {recursive: true});
  const elf = path.join(card, 'game.elf');
  const pak = path.join(card, 'GAME.PAK');
  fs.copyFileSync(path.join(build(project), 'build/bin/game.elf'), elf);
  run(cook, ['cook', path.join(project, 'project.p2proj'), pak, ...scene]);
  files.push([`${folder}/game.elf`, elf], [`${folder}/GAME.PAK`, pak]);
};
for (const [folder, given] of samples) {
  let project = given;
  if (!project) {
    const [template, title] = templates[folder];
    project = path.join(work, template);
    run(cook, ['new', project, title, template]);
  }
  pack(folder, project);
}
if (!options.project) {
  const bench = path.join(work, 'benchmark');
  run(cook, ['new', bench, 'Benchmarks', 'benchmark']);
  for (const file of fs.readdirSync(path.join(bench, 'scenes')).filter(f => /^\d\d_/.test(f)).sort())
    pack(`P2EBENCH/${file.replace('.p2scene', '')}`, bench, `scenes/${file}`);
}

// Exports embed PS2SDK modules, so the package carries its license text.
const suite = process.platform === 'win32' ? path.join(process.env.LOCALAPPDATA ?? '', 'ps2build') : null;
const license = suite && path.join(suite, 'licenses/core/LICENSE');
if (license && fs.existsSync(license)) fs.copyFileSync(license, path.join(out, 'PS2SDK-LICENSE.txt'));
else console.warn('PS2SDK license text not found: add it before giving the package to anyone.');
fs.copyFileSync(path.join(root, 'tools/hardware/CHECKLIST.md'), path.join(out, 'CHECKLIST.md'));

const modules = fs.readdirSync(path.join([...builds.values()][0], 'build/generated'))
  .filter(f => f.endsWith('_irx.c')).map(f => f.slice(0, -'_irx.c'.length));
fs.writeFileSync(path.join(out, 'BUILD.txt'), [
  `Build identifier: ${id} (shown in the log and on the error screen)`,
  `Source commit:    ${commit}${dirty ? ' plus uncommitted changes' : ''}`,
  `Built:            ${new Date().toISOString()} on ${process.platform}, node ${process.version}`,
  '',
  run('ps2build', ['version']).trim(),
  '',
  ...files.map(([name, file]) => `SHA-256 ${sha256(file)}  ${name} (${fs.statSync(file).size} bytes)`),
  `Embedded IOP modules: ${modules.join(', ')}`,
  '',
].join('\n'));
fs.rmSync(work, {recursive: true, force: true});

const bytes = files.reduce((sum, [, file]) => sum + fs.statSync(file).size, 0);
console.log(`Hardware test package: ${out}
  Copy the folders in ${path.join(out, 'copy-to-device')}
    to the root of a FAT32 or exFAT USB stick, then start mass:/P2E/game.elf
    or to memory card slot 1, then start mc0:/P2E/game.elf
    (${bytes} bytes for every folder; a memory card may not hold them all).
  Follow CHECKLIST.md and record results with the values in BUILD.txt.`);
