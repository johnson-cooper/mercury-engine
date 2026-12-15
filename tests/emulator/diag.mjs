// node tests/emulator/diag.mjs <cooked platformer directory>
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {copyFileSync, cpSync, mkdtempSync, readFileSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {run} from './diagnostics.mjs';
import {stageRuntime} from './stage.mjs';

const project = process.argv[2];
assert(project, 'Provide a cooked platformer directory');
const instance = JSON.parse(execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', 'status']));
assert.equal(instance.running, false);
const root = resolve(mkdtempSync('runtime/ps2/build/diag-'));
console.log(root);
stageRuntime(root);
const cwd = join(root, 'ps2');
cpSync('runtime/ps2/diag', join(cwd, 'diag'), {recursive: true});
const yaml = readFileSync('runtime/ps2/diag.yaml', 'utf8');
const modules = text => text.match(/embed_irx: \[([^\]]+)\]/)[1].split(/,\s*/);
const normal = modules(readFileSync('runtime/ps2/staged.yaml', 'utf8'));
for (const name of modules(yaml)) assert(normal.includes(name), name);

const build = async (variant, config) => {
  writeFileSync(join(cwd, 'diag.yaml'), config);
  const log = execFileSync('ps2build', ['build', '-c', 'diag.yaml', '--toolchain', 'gcc'], {cwd, encoding: 'utf8'});
  assert.doesNotMatch(log, /warning:/i);
  const elf = join(root, variant + '.elf');
  copyFileSync(join(cwd, 'build/bin/diag.elf'), elf);
  const text = await run({root, elf}, variant, /P2E diagnostic saved=1/, 80, true);
  const records = text.match(/P2E diag .+/g);
  assert.deepEqual(readFileSync(join(root, 'P2EDIAG.TXT'), 'utf8').trim().split(/\r?\n/), records);
  const summary = records.pop();
  const steps = 'boot modules iop memory pad video timing storage audio card render'.split(' ');
  assert.equal(records.length, steps.length);
  const counts = {PASS: 0, FAIL: 0, SKIP: 0, UNKNOWN: 0};
  records.forEach((record, i) => {
    const match = record.match(/^P2E diag v=1 step=(\w+) result=(PASS|FAIL|UNKNOWN|SKIP) code=(-?\d+)(?: \w+=-?\d+)*$/);
    assert(match, record);
    assert.equal(match[1], steps[i]);
    assert(text.indexOf('P2E testing ' + steps[i]) >= 0 && text.indexOf('P2E testing ' + steps[i]) < text.indexOf(record));
    ++counts[match[2]];
    if (match[2] === 'SKIP') assert.match(record, / reason=[1-9]/);
  });
  assert.equal(summary, `P2E diag v=1 step=summary result=${counts.FAIL ? 'FAIL' : 'PASS'} pass=${counts.PASS} fail=${counts.FAIL} skip=${counts.SKIP} unknown=${counts.UNKNOWN}`);
  console.log(variant, summary);
  return text;
};

const pak = join(root, 'GAME.PAK');
copyFileSync(join(project, 'GAME.PAK'), pak);
const normalRun = await build('unattended', yaml);
assert.doesNotMatch(normalRun, /MCMAN|MCSERV|result=FAIL/i);
assert.match(normalRun, /step=iop result=PASS code=0 free=[1-9]\d+ largest=[1-9]\d+/);
for (const step of ['video', 'audio', 'render']) assert(normalRun.includes('step=' + step + ' result=UNKNOWN'));
assert.match(normalRun, /step=render result=UNKNOWN code=0 sprites=66/);
assert.match(normalRun, /step=card result=SKIP code=0 reason=2/);
assert.match(normalRun, /pass=7 fail=0 skip=1 unknown=3/);

// Force storage failure. Simulate a negative video answer, then explicit
// card consent. Only the disposable folder card in run() can be queried.
writeFileSync(pak, 'bad');
writeFileSync(join(cwd, 'diag/input.c'), `#include <libpad.h>
#include <stdio.h>
int __wrap_padGetState(int port, int slot)
{
    (void)port;
    (void)slot;
    return PAD_STATE_STABLE;
}
unsigned char __wrap_padRead(int port, int slot, struct padButtonStatus *pad)
{
    (void)port;
    (void)slot;
    static int n;
    ++n;
    if (n == 5) printf("P2E injected triangle\\n");
    pad->btns = ~(n == 3 ? PAD_CIRCLE : n == 5 ? PAD_TRIANGLE : 0);
    return 8;
}
int __real_boot_load_card_modules(void);
int __wrap_boot_load_card_modules(void)
{
    printf("P2E loading card drivers\\n");
    return __real_boot_load_card_modules();
}
`);
const second = await build('damaged', yaml.replace('ldflags: [',
  'ldflags: ["-Wl,--wrap=padGetState,--wrap=padRead,--wrap=boot_load_card_modules", '));
assert.match(second, /step=video result=FAIL/);
assert.match(second, /step=storage result=FAIL/);
assert.match(second, /step=audio result=SKIP/);
assert.match(second, /step=render result=SKIP/);
assert.match(second, /P2E injected triangle[\s\S]*P2E loading card drivers[\s\S]*step=card result=PASS/);
assert.equal(second.match(/P2E loading card drivers/g).length, 1);
console.log('PASS diagnostic report, unknowns, card consent and failure propagation');
