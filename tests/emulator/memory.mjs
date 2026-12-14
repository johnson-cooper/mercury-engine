// Exceed each memory budget on purpose and expect the visible error, then check
// that P2E_MEMSTATS=0 builds and runs without the accounting.
//   node tests/emulator/memory.mjs <cooked platformer directory>
// Needs ps2build on PATH and this worktree's instance set up and stopped.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { copyFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { EMU_DIR } from '../../tools/emulator/lib.mjs';

const project = process.argv[2];
if (!project || !existsSync(join(project, 'GAME.PAK')))
  throw new Error('Usage: node tests/emulator/memory.mjs <directory with a cooked platformer GAME.PAK>');
const root = resolve(mkdtempSync('runtime/ps2/build/memory-'));
const template = readFileSync('runtime/ps2/staged.yaml', 'utf8');
if (!template.includes('ldflags: [') || !template.includes('    debug: true\n') && !template.includes('    debug: true\r\n'))
  throw new Error('Update this test for the current template');

// Runs inside the game loop, so the next memory report sees the damage.
const overrun = body => `#include <stdlib.h>
#include <string.h>
#include "p2e/runtime.h"
void __real_p2e_world_update(P2eWorld *world, float dt, const P2eInput *input);
void __wrap_p2e_world_update(P2eWorld *world, float dt, const P2eInput *input);
${body}
void __wrap_p2e_world_update(P2eWorld *world, float dt, const P2eInput *input)
{
    static int done;
    if (!done) done = 1, overrun();
    __real_p2e_world_update(world, dt, input);
}
`;
const variants = {
  stack: {source: overrun(`static __attribute__((noinline)) void overrun(void)
{
    volatile unsigned char deep[124 * 1024];
    for (unsigned i = 0; i < sizeof deep; i += 256) deep[i] = 1;
}`), error: 'EE stack budget exceeded'},
  heap: {source: overrun(`static void overrun(void)
{
    void *volatile block = malloc(300 * 1024);
    (void)block;
}`), error: 'EE heap budget exceeded'},
  off: {define: 'P2E_MEMSTATS=0'},
};

const log = join(EMU_DIR, 'pcsx2/logs/emulog.txt');
const instance = (...args) => execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', ...args], {stdio: ['ignore', 2, 2]});
for (const [name, variant] of Object.entries(variants)) {
  const stage = join(root, name);
  mkdirSync(join(stage, 'ps2'), {recursive: true});
  cpSync('runtime/common', join(stage, 'common'), {recursive: true});
  cpSync('runtime/ps2/ee', join(stage, 'ps2/ee'), {recursive: true});
  cpSync('runtime/ps2/iop', join(stage, 'ps2/iop'), {recursive: true});
  let yaml = template;
  if (variant.source) {
    writeFileSync(join(stage, 'ps2/ee/overrun.c'), variant.source);
    yaml = yaml.replace('ldflags: [', 'ldflags: ["-Wl,--wrap=p2e_world_update", ');
  }
  if (variant.define) yaml = yaml.replace('    debug: true', `    defines: [${variant.define}]\n    debug: true`);
  writeFileSync(join(stage, 'ps2.yaml'), yaml);
  execFileSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, stdio: ['ignore', 2, 2]});
  copyFileSync(join(project, 'GAME.PAK'), join(stage, 'build/bin/GAME.PAK'));
  rmSync(log, {force: true});
  instance('launch', '--elf', join(stage, 'build/bin/game.elf'));
  try {
    const done = variant.error ? /P2E ERROR (.+)/ : /P2E heartbeat frame=120 .*pad=1 /;
    const deadline = Date.now() + 30000;
    let found, text = '';
    while (!found && Date.now() < deadline) {
      await delay(250);
      if (existsSync(log)) found = (text = readFileSync(log, 'utf8')).match(done);
    }
    assert(found, `${name}: nothing to judge within 30 s`);
    if (variant.error) assert.equal(found[1].trim(), variant.error);
    else assert.doesNotMatch(text, /P2E (mem|ERROR)/);
    console.log('PASS', name, variant.error ?? 'runs without P2E mem lines');
    for (const line of text.match(/P2E mem .*/g)?.slice(-1) ?? []) console.log(line.trim());
  } finally {
    instance('stop');
  }
}
