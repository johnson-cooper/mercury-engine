// Contract C16 in this worktree's private PCSX2 instance: the console's voice
// choices and the SPU2 volume registers it reads back match the host's
// (tests/fixtures/mixer/expected.txt, which core.audio checks), and the cost of
// the audio step is printed. It does not show that anything sounds right.
// Run from the repository root, with the instance set up and stopped.
//   node tests/emulator/mixer.mjs <p2cook>
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {copyFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {stageRuntime} from './stage.mjs';
import {wav} from './streams.mjs';

const cook = process.argv[2];
assert(cook, 'Usage: node tests/emulator/mixer.mjs <p2cook>');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop this worktree’s private instance first');
assert.match(readFileSync(join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), 'utf8'), /^ExtraMemory\s*=\s*false\s*$/mi);
mkdirSync('build', {recursive: true});
const root = resolve(mkdtempSync('build/mixer-emu-'));
console.log(root);

const fixture = 'tests/fixtures/mixer';
const project = join(root, 'project');
cpSync(join(fixture, 'project'), project, {recursive: true});
mkdirSync(join(project, 'assets'), {recursive: true});
// As core.audio builds them: at 16,800 Hz a step is 280 samples. The music is
// long enough to be streamed by the IOP.
[['short', '1a1', 16800, 12], ['mid', '1a2', 16800, 120], ['long', '1a3', 16800, 900], ['music', '1a4', 48000, 720]]
  .forEach(([name, id, rate, steps]) => {
  writeFileSync(join(project, 'assets', name + '.wav'), wav(rate, steps / 60, 40));
  writeFileSync(join(project, 'assets', name + '.wav.meta'), JSON.stringify({id: id.padStart(16, '0')}));
});

stageRuntime(root, project);
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('debug: true') && yaml.includes('ldflags: ['));
writeFileSync(join(root, 'ps2.yaml'), yaml
  .replace('debug: true', 'debug: true\n    defines: [P2E_PROFILE=1]')
  .replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update,--wrap=p2e_mixer_update,--wrap=profile_frame", '));
copyFileSync('tests/emulator/mixer.c', join(root, 'ps2/ee/mixer_test.c'));
copyFileSync(join(fixture, 'replay.h'), join(root, 'ps2/ee/mixer_replay.h'));
const build = spawnSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: root, encoding: 'utf8'});
const output = (build.stdout ?? '') + (build.stderr ?? '');
writeFileSync(join(root, 'build.log'), output);
if (build.error) throw build.error;
assert.equal(build.status, 0, output);
assert.doesNotMatch(output, /\bwarning:/i);

const bin = join(root, 'build/bin');
execFileSync(cook, ['cook', join(project, 'project.p2proj'), join(bin, 'GAME.PAK')], {stdio: 'inherit'});
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
let text = '';
rmSync(log, {force: true});
try {
  instance('launch', '--elf', join(bin, 'game.elf'));
  const deadline = Date.now() + 90000;
  while (Date.now() < deadline && !/P2E mix done|P2E ERROR/.test(text)) {
    await delay(500);
    if (existsSync(log)) text = readFileSync(log, 'utf8');
  }
} finally {
  instance('stop');
  writeFileSync(join(root, 'run.log'), text);
}
assert.doesNotMatch(text, /P2E (ERROR|CRASH|WARNING|scripts unresolved)/);
assert.match(text, /P2E audio frame=\d+ scene=\d+ starts=1 /, 'The music should have streamed, and only once');
assert.match(text, /P2E mix done/, 'The sequence did not finish');
const printed = [...text.matchAll(/P2E mix: (.+?)\r?$/gm)].map(match => match[1]);
writeFileSync(join(root, 'mix.txt'), printed.join('\n') + '\n');
const expected = readFileSync(join(fixture, 'expected.txt'), 'utf8').trim().split(/\r?\n/);
for (let i = 0; i < Math.max(expected.length, printed.length); ++i)
  assert.equal(printed[i], expected[i], `Line ${i + 1} differs; see ${join(root, 'mix.txt')}`);
const choices = expected.filter(line => line.startsWith('voice ')).length;
const registers = expected.filter(line => line.startsWith('registers ')).length;
console.log(text.match(/P2E mix cost .+/)[0].trim());
console.log(`PASS mixer: ${choices} voice lines and ${registers} register lines match the host (${root})`);
