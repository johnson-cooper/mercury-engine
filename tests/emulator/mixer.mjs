// Contracts C16 and C17 in this worktree's private PCSX2 instance: the console's
// voice choices, the SPU2 volume and pitch registers it reads back and which
// voices' envelopes are up match the host's (tests/fixtures/mixer/expected.txt,
// which core.audio checks), and the cost of the audio step is printed. It does
// not show that anything sounds right.
// A frame that runs two steps during a music fade skips that step's fade line,
// so the console's fade lines need only be the host's in order, ends included.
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
[['short', '1a1', 16800, 12], ['mid', '1a2', 16800, 120], ['long', '1a3', 16800, 900], ['music', '1a4', 48000, 720],
 ['hum', '1a5', 16800, 30, true], ['tune', '1a6', 22050, 60]]
  .forEach(([name, id, rate, steps, loops]) => {
  writeFileSync(join(project, 'assets', name + '.wav'), wav(rate, steps / 60, 40));
  writeFileSync(join(project, 'assets', name + '.wav.meta'), JSON.stringify({id: id.padStart(16, '0'), loops}));
});

stageRuntime(root, project);
const yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8');
assert(yaml.includes('debug: true') && yaml.includes('ldflags: ['));
writeFileSync(join(root, 'ps2.yaml'), yaml
  .replace('debug: true', 'debug: true\n    defines: [P2E_PROFILE=1]')
  .replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update,--wrap=p2e_mixer_update,--wrap=p2e_mixer_scene,' +
    '--wrap=profile_frame", '));
copyFileSync('tests/emulator/mixer.c', join(root, 'ps2/ee/mixer_test.c'));
copyFileSync(join(fixture, 'replay.h'), join(root, 'ps2/ee/mixer_replay.h'));
const build = spawnSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: root, encoding: 'utf8'});
const output = (build.stdout ?? '') + (build.stderr ?? '');
writeFileSync(join(root, 'build.log'), output);
if (build.error) throw build.error;
assert.equal(build.status, 0, output);
assert.doesNotMatch(output, /\bwarning:/i);

const bin = join(root, 'build/bin');
// The fixture puts a looping sound in a trigger's field on purpose. That warning
// is the only one the cook may give, and it is not repeated here: the suite
// fails a step that prints one.
const cooked = spawnSync(cook, ['cook', join(project, 'project.p2proj'), join(bin, 'GAME.PAK')], {encoding: 'utf8'});
if (cooked.error) throw cooked.error;
const said = cooked.stdout + cooked.stderr;
writeFileSync(join(root, 'cook.log'), said);
assert.equal(cooked.status, 0, said);
assert.deepEqual(said.match(/^warning:.*$/gm)?.map(line => line.trim()),
  ['warning: Hum: hum.wav has Loops on, so it will not play as the trigger sound.']);
process.stdout.write(said.replace(/^warning:.*\r?\n/gm, ''));
const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
let text = '';
rmSync(log, {force: true});
try {
  instance('launch', '--elf', join(bin, 'game.elf'));
  const deadline = Date.now() + 180000;
  while (Date.now() < deadline && !/P2E mix done|P2E ERROR/.test(text)) {
    await delay(500);
    if (existsSync(log)) text = readFileSync(log, 'utf8');
  }
} finally {
  instance('stop');
  writeFileSync(join(root, 'run.log'), text);
}
assert.doesNotMatch(text, /P2E (ERROR|CRASH|WARNING|scripts unresolved)/);
// Once at boot and once when scene C brings it back after B's own music.
const starts = [...text.matchAll(/P2E audio frame=\d+ scene=\d+ starts=(\d+) /g)].map(match => +match[1]);
assert.equal(starts[0], 1, 'The music should have streamed');
assert.equal(starts.at(-1), 2, 'The streamed music should have started twice, and no more');
assert.match(text, /P2E mix done/, 'The sequence did not finish');
const printed = [...text.matchAll(/P2E mix: (.+?)\r?$/gm)].map(match => match[1]);
writeFileSync(join(root, 'mix.txt'), printed.join('\n') + '\n');
const expected = readFileSync(join(fixture, 'expected.txt'), 'utf8').trim().split(/\r?\n/);
const isFade = line => line.startsWith('fade ');
const choose = (lines, fades) => lines.filter(line => isFade(line) === fades);
const [got, want] = [choose(printed, false), choose(expected, false)];
for (let i = 0; i < Math.max(want.length, got.length); ++i)
  assert.equal(got[i], want[i], `Line ${i + 1} of those without fades differs; see ${join(root, 'mix.txt')}`);
// The fade lines, and where each run of them stands among the other lines.
let at = 0;
for (const line of printed) {
  if (!isFade(line)) {
    at = expected.indexOf(line, at) + 1;
    continue;
  }
  const next = expected.indexOf(line, at);
  assert(next >= 0 && expected.slice(at, next).every(isFade), `"${line}" is not the host's here; see ${root}`);
  at = next + 1;
}
for (const end of ['fade 0', 'fade 4096'])
  assert.equal(got.length && printed.filter(l => l === end).length, expected.filter(l => l === end).length, end);
const fadeLines = choose(printed, true).length, fadeWanted = choose(expected, true).length;
assert(fadeLines > fadeWanted * 0.8, `Only ${fadeLines} of ${fadeWanted} fade lines`);
const between = [...text.matchAll(/P2E mixfade: ([0-9a-f]{4})/g)].map(match => parseInt(match[1], 16))
  .filter(level => level > 0 && level < 0x1800);
assert(between.length >= 2, 'The music register was never seen part way through a fade');
const choices = expected.filter(line => line.startsWith('voice ')).length;
const registers = expected.filter(line => line.startsWith('registers ')).length;
console.log(text.match(/P2E mix cost .+/)[0].trim());
const pitches = expected.filter(line => /^(sounding|pitches) /.test(line)).length;
console.log(`PASS mixer: ${choices} voice, ${registers} volume register, ${pitches} envelope and pitch and ` +
  `${fadeLines}/${fadeWanted} fade lines match the host; ${between.length} faded music levels read back (${root})`);
