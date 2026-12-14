// MMCE boots in this worktree's private PCSX2 instance. PCSX2 emulates no MMCE
// device, so the module's own file system CANNOT be tested here. What can:
//   slot1, slot2  the path is handled, the IOP stack starts, the wait ends with
//                 a clear error naming the slot.
//   driver        mmceman failing to load is reported.
//   disabled      a build with P2E_MMCE=0 rejects the path before resetting the IOP.
//   stack         the shipping IOP stack of an MMCE boot (MMCEMAN with PS2SDK's
//                 SIO2MAN, PADMAN, MCMAN and MCSERV) keeps pads,
//                 memory card saves, audio and streaming working. File opens of
//                 mmce0: are redirected to host: (mmce_stack.c).
//                 saves.mjs <p2cook> mmce runs every card case on that stack.
// The instance must be set up and stopped. Run from the repository root.
//   node tests/emulator/mmce.mjs <p2cook> [slot1|slot2|driver|stack|disabled ...]
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {basename, join, resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {EMU_DIR} from '../../tools/emulator/lib.mjs';
import {setIni, superblock} from './card.mjs';
import {stageRuntime} from './stage.mjs';
import {fields, fixture, judge} from './streams.mjs';

const [cook, ...chosen] = process.argv.slice(2);
const all = ['slot1', 'slot2', 'driver', 'stack', 'disabled'];
assert(cook && chosen.every(c => all.includes(c)), `Usage: node tests/emulator/mmce.mjs <p2cook> [${all.join('|')} ...]`);
const cases = chosen.length ? chosen : all;
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {encoding: 'utf8'});
assert.equal(JSON.parse(instance('status')).running, false, 'Stop the private instance first');
const ini = join(EMU_DIR, 'pcsx2/inis/PCSX2.ini'), log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const original = readFileSync(ini, 'utf8');
assert.match(original, /^ExtraMemory\s*=\s*false\s*$/mi);
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/mmce-'));
console.log(root);

// PCSX2 only starts an ELF from host:, so main() is handed a launcher's argv[0].
function build(name, argument, {sources = {}, wraps = []} = {}) {
  const stage = join(root, 'stage-' + name);
  stageRuntime(stage);
  const main = `int __real_main(int argc, char **argv);
int __wrap_main(int argc, char **argv);

int __wrap_main(int argc, char **argv)
{
    static char path[] = "${argument}";
    static char *arguments[] = {path, 0};
    (void)argc;
    (void)argv;
    return __real_main(1, arguments);
}
`;
  // mmce_stack.c brings its own main wrapper.
  const stack = wraps.includes('open');
  if (!stack) writeFileSync(join(stage, 'ps2/ee/bootpath.c'), main);
  for (const [file, text] of Object.entries(sources)) writeFileSync(join(stage, 'ps2/ee', file), text);
  let template = readFileSync('runtime/ps2/staged.yaml', 'utf8');
  if (name === 'disabled') template = template.replace('    ldflags:', '    defines: [P2E_MMCE=0]\n    ldflags:');
  assert(template.includes('ldflags: ['), 'Update the linker flags for the current template');
  const flags = ['main', ...wraps].map(w => '--wrap=' + w).join(',');
  writeFileSync(join(stage, 'ps2.yaml'), template.replace('ldflags: [', `ldflags: ["-Wl,${flags}", `));
  const built = execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
  assert.doesNotMatch(built, /\bwarning:/i, 'The build has warnings');
  return join(stage, 'build/bin/game.elf');
}

// Fails the load of one embedded module.
const brokenDriver = `#include <loadfile.h>
#include "mmceman_irx.h"

int __real_SifExecModuleBuffer(void *, u32, u32, const char *, int *);
int __wrap_SifExecModuleBuffer(void *, u32, u32, const char *, int *);
int __wrap_SifExecModuleBuffer(void *irx, u32 bytes, u32 arg_len, const char *args, int *result)
{
    if (irx == (void *)mmceman_irx) return -1;
    return __real_SifExecModuleBuffer(irx, bytes, arg_len, args, result);
}
`;

const card = mkdtempSync(join(EMU_DIR, 'pcsx2/memcards/p2e-mmce-'));
async function run(name, elf, finished, seconds) {
  let settings = setIni(original, 'Folders', 'MemoryCards', 'memcards');
  settings = setIni(settings, 'MemoryCards', 'Slot1_Filename', basename(card));
  settings = setIni(settings, 'MemoryCards', 'Slot1_Enable', 'true');
  settings = setIni(settings, 'MemoryCards', 'Slot2_Enable', 'false');
  settings = setIni(settings, 'USB1', 'Type', 'None');
  writeFileSync(ini, settings);
  rmSync(log, {force: true});
  instance('launch', '--elf', elf);
  let text = '';
  try {
    const deadline = Date.now() + seconds * 1000;
    while (Date.now() < deadline) {
      await delay(500);
      if (!existsSync(log)) continue;
      text = readFileSync(log, 'utf8');
      if (/P2E ERROR/.test(text) || finished.test(text)) break;
    }
  } finally {
    instance('stop');
    writeFileSync(join(root, name + '.log'), text);
  }
  return text.split(/\r?\n/).map(line => line.replace(/^\[[^\]]*\]\s*/, ''));
}

let failed = 0;
try {
  for (const name of cases) {
    console.log('---', name);
    rmSync(card, {recursive: true, force: true});
    mkdirSync(card);
    writeFileSync(join(card, '_pcsx2_superblock'), superblock());
    try {
      if (name === 'stack') {
        const project = join(root, name);
        fixture(project, {long: 420, quads: 60});
        const pak = join(project, 'GAME.PAK');
        execFileSync(cook, ['cook', join(project, 'project.p2proj'), pak], {encoding: 'utf8'});
        const bytes = readFileSync(pak);
        const gameId = bytes.readUInt32LE(24).toString(16).toUpperCase().padStart(8, '0');
        const built = build(name, 'mmce0:/P2E/game.elf', {
          sources: {'mmce_stack.c': readFileSync('tests/emulator/mmce_stack.c', 'utf8'),
                    'streaming.c': readFileSync('tests/emulator/streaming.c', 'utf8')},
          wraps: ['p2e_world_update', 'open', 'boot_pak_full_path'],
        });
        const elf = join(project, gameId + '.elf'); // PCSX2 filters saves by ELF name
        copyFileSync(built, elf);
        const lines = await run(name, elf, /P2E stream done[\s\S]*P2E audio [\s\S]*P2E audio /, 180);
        assert(lines.includes('P2E boot mmce0:/P2E/game.elf device=mmce'), 'Not booted as MMCE');
        assert(lines.some(l => l.includes('MMCEMAN')), 'The MMCE module did not report');
        judge(name, lines, bytes.length, bytes.readUInt32LE(28));
        const beats = lines.filter(l => l.startsWith('P2E heartbeat ')).map(fields);
        assert(beats.length > 2 && beats.slice(1).every(b => b.pad === 1), 'The pad was lost');
        console.log('PASS stack: pad, saves and streaming work on the MMCE IOP stack');
      } else {
        const slot = name === 'slot2' ? 1 : 0;
        const elf = name === 'driver'
          ? build(name, 'mmce0:/P2E/game.elf', {sources: {'broken.c': brokenDriver}, wraps: ['SifExecModuleBuffer']})
          : build(name, `mmce${slot}:/P2E/game.elf`);
        const lines = await run(name, elf, /P2E ERROR/, 90);
        const error = lines.find(l => l.startsWith('P2E ERROR '));
        const expected = name === 'disabled' ? 'P2E ERROR This build does not include MMCE support'
          : name === 'driver' ? 'P2E ERROR Cannot load the MMCE driver'
          : `P2E ERROR Cannot open GAME.PAK: no MMCE device answered in slot ${slot + 1} after 10 s`;
        assert.equal(error, expected);
        assert(lines.includes(`P2E boot mmce${slot}:/P2E/game.elf device=mmce`), 'Not booted as MMCE');
        console.log(`PASS ${name}: ${error.slice(10)}`);
      }
    } catch (error) {
      ++failed;
      console.log(`FAIL ${name}: ${error.message}`);
    }
  }
} finally {
  writeFileSync(ini, original);
  rmSync(card, {recursive: true, force: true});
}
console.log(failed ? `FAIL ${failed} of ${cases.length} (${root})` : `PASS mmce: ${cases.join(' ')} (${root})`);
process.exit(failed ? 1 : 0);
