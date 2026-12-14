// VCL has no preprocessor, so draw.vcl spells VU1 addresses as numbers, each
// marked `; @EXPRESSION`. Check them against vu_layout.h. Needs no emulator.
//   node tests/emulator/vu_layout.mjs
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const macros = {};
const value = expression => {
  const text = expression.replace(/[A-Z_][A-Z0-9_]*/g, name => {
    assert(name in macros, 'Unknown layout name ' + name);
    return macros[name];
  });
  assert.match(text, /^[\d+\-*/ ()]+$/, expression);
  return Function('return ' + text)();
};
const header = readFileSync('runtime/ps2/ee/vu_layout.h', 'utf8');
for (const [, name, body] of header.matchAll(/^#define ((?:VU|GUARD)_\w+) +([^/\r\n]+)/gm))
  macros[name] = value(body.trim());

let checked = 0;
for (const [index, line] of readFileSync('runtime/ps2/ee/draw.vcl', 'utf8').split(/\r?\n/).entries()) {
  const marked = line.match(/^(.*?) *; @(\S+)$/);
  if (!marked) continue;
  const [, code, expression] = marked;
  // The marked operand is a load or store offset, else the last operand.
  const operand = code.match(/(\d+)\(\w+\)/) ?? code.match(/(\d+) *$/);
  assert(operand, `draw.vcl:${index + 1}: no number to check`);
  assert.equal(Number(operand[1]), value(expression), `draw.vcl:${index + 1}: ${expression}`);
  checked++;
}
assert(checked > 60, 'Expected the layout marks in draw.vcl');
console.log(`PASS ${checked} VU1 addresses match vu_layout.h`);
