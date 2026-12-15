// Compares the records in docs/orchestration/ with the repository.
//   node tools/orchestration/check.mjs      from the integration worktree
// Prints what is really there, then every mismatch. Exit code 1 if there is one.
// It only reads: nothing is changed, cleaned or removed.
import {execFileSync} from 'node:child_process';
import {readFileSync} from 'node:fs';
import {join} from 'node:path';

// Commits touching these make the records out of date until STATUS.md is synced again.
const CODE = ['runtime', 'editor', 'tools', 'tests', 'samples', 'CMakeLists.txt'];
const STATES = ['planned', 'in-progress', 'blocked', 'done'];

const git = (...args) =>
  execFileSync('git', args, {encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe']}).trimEnd();
const succeeds = (...args) => {
  try { git(...args); return true; } catch { return false; }
};
const root = git('rev-parse', '--show-toplevel');
const read = name => readFileSync(join(root, 'docs/orchestration', name), 'utf8').replaceAll('\r\n', '\n');
const problems = [];

// What is really there.
const current = git('branch', '--show-current');
console.log(`HEAD ${git('rev-parse', '--short', 'HEAD')} on ${current || '(detached)'}`);
const worktrees = git('worktree', 'list', '--porcelain').split(/\n\n/).map(block => ({
  path: block.match(/^worktree (.+)$/m)?.[1],
  head: block.match(/^HEAD (.+)$/m)?.[1],
  branch: block.match(/^branch refs\/heads\/(.+)$/m)?.[1],
})).filter(w => w.path);
console.log('Worktrees:');
for (const w of worktrees) {
  let dirty = 'unreadable';
  try { dirty = git('-C', w.path, 'status', '--porcelain').split('\n').filter(Boolean).length; }
  catch { problems.push(`Cannot read worktree ${w.path}`); }
  const ahead = git('rev-list', '--count', `HEAD..${w.head}`);
  console.log(`  ${w.path}  ${w.branch ?? 'detached'}  ${w.head.slice(0, 7)}  uncommitted=${dirty}  not-in-HEAD=${ahead}`);
}
const branches = git('for-each-ref', 'refs/heads', '--format=%(refname:short)').split('\n');
const stashes = git('stash', 'list');
if (stashes) console.log('Stashes (shared by all worktrees):\n' + stashes);
if (succeeds('rev-parse', '--verify', 'origin/main'))
  console.log(`Commits not on origin/main: ${git('rev-list', '--count', 'origin/main..HEAD')}`);

// WORKERS.md knows every branch and worktree.
const workers = read('WORKERS.md');
for (const branch of branches)
  if (!workers.includes('`' + branch + '`')) problems.push(`WORKERS.md does not list branch ${branch}`);
for (const w of worktrees)
  if (!workers.toLowerCase().includes('`' + w.path.toLowerCase() + '`'))
    problems.push(`WORKERS.md does not list worktree ${w.path}`);

// TASKS.md: unique IDs, known states, and evidence behind everything marked done.
const results = new Set([...read('TEST_RESULTS.md').matchAll(/^### (R-\d{3})\b/gm)].map(m => m[1]));
const tasks = new Map();
for (const block of read('TASKS.md').split(/^### /m).slice(1)) {
  const id = block.match(/^([A-Z]-\d+)\b/)?.[1];
  if (!id) { problems.push(`TASKS.md: heading without a task ID: ${block.split('\n')[0]}`); continue; }
  if (tasks.has(id)) problems.push(`TASKS.md: ${id} appears twice`);
  const field = name => block.split(/^## /m)[0]
    .match(new RegExp(`^- ${name}: *(.*(?:\\n  .*)*)`, 'm'))?.[1].trim() ?? '';
  tasks.set(id, {
    status: field('Status').split(/[\s,.;(]/)[0],
    acceptance: field('Acceptance'),
    evidence: field('Evidence'),
    needs: field('Depends on').match(/[A-Z]-\d+/g) ?? [],
  });
}
for (const [id, task] of tasks) {
  if (!STATES.includes(task.status)) problems.push(`TASKS.md: ${id} has status "${task.status}"`);
  if (!task.acceptance) problems.push(`TASKS.md: ${id} has no acceptance criteria`);
  for (const need of task.needs) {
    if (!tasks.has(need)) problems.push(`TASKS.md: ${id} depends on unknown ${need}`);
    else if (task.status === 'done' && tasks.get(need).status !== 'done')
      problems.push(`TASKS.md: ${id} is done but ${need} is not`);
  }
  if (task.status !== 'done') continue;
  const cited = task.evidence.match(/R-\d{3}/g) ?? [];
  if (!cited.length) problems.push(`TASKS.md: ${id} is done without a test record`);
  for (const record of cited)
    if (!results.has(record)) problems.push(`TASKS.md: ${id} cites missing ${record}`);
  for (const [, hash] of task.evidence.matchAll(/`([0-9a-f]{7,40})`/g))
    if (!succeeds('cat-file', '-e', hash + '^{commit}')) problems.push(`TASKS.md: ${id} cites missing commit ${hash}`);
}
console.log(`Tasks: ${STATES.map(s => `${[...tasks.values()].filter(t => t.status === s).length} ${s}`).join(', ')}`);

// STATUS.md was written after the last code change.
const synced = read('STATUS.md').match(/Synced with code at: `([0-9a-f]{7,40})`/)?.[1];
if (!synced) problems.push('STATUS.md has no "Synced with code at: `<commit>`" line');
else if (!succeeds('merge-base', '--is-ancestor', synced, 'HEAD'))
  problems.push(`STATUS.md is synced with ${synced}, which is not part of this branch`);
else {
  const later = git('log', '--oneline', `${synced}..HEAD`, '--', ...CODE);
  if (later) problems.push(`Code changed since the records were synced (${synced}):\n${later}`);
}
const unsaved = git('-C', root, 'status', '--porcelain', '--', ...CODE);
if (unsaved) console.log('Note: uncommitted code here. HANDOFF.md should say what it is:\n' + unsaved);

if (problems.length) {
  console.log('\nOUT OF SYNC\n- ' + problems.join('\n- '));
  process.exit(1);
}
console.log('Records agree with the repository.');
