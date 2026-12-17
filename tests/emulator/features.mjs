// Run from the repository root, with the private instance stopped.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {cpSync, existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, statSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {run} from './diagnostics.mjs';
import {stageRuntime} from './stage.mjs';
import {fields, wav} from './streams.mjs';

const cook = process.argv[2];
assert(cook, 'Usage: node tests/emulator/features.mjs <p2cook>');
const status = execFileSync('node', ['tools/emulator/pcsx2-instance.mjs', 'status']);
assert.equal(JSON.parse(status).running, false);
mkdirSync('runtime/ps2/build', {recursive: true});
const root = resolve(mkdtempSync('runtime/ps2/build/features-'));
console.log(root);
const all = ['2d', '3d', 'audio', 'music-stream', 'save', 'mmce', 'skinning', 'sectors', 'particles', 'vehicles'];
const without = (...off) => all.filter(f => !off.includes(f));
const cases = {
  default: all, full: all, no2d: without('2d'), no3d: without('3d', 'skinning', 'sectors', 'vehicles'), noskin: without('skinning'),
  nosectors: without('sectors'), noparticle: without('particles'),
  novehicle: without('vehicles'),
  silent: without('audio', 'music-stream'), resident: without('music-stream'),
  nosave: without('save'), nommce: without('mmce'), only2d: ['2d'], only3d: ['3d']
};
// The build file is the one the editor writes, or the template as it is.
function build(stage, manifest, defaults = false) {
  const template = 'runtime/ps2/staged.yaml', yaml = join(stage, 'ps2.yaml');
  if (defaults) writeFileSync(yaml, readFileSync(template));
  else execFileSync(cook, ['ps2yaml', manifest, template, yaml]);
  const result = spawnSync('ps2build', ['build', '--toolchain', 'gcc'], {cwd: stage, encoding: 'utf8'});
  if (result.error) throw result.error;
  const output = result.stdout + result.stderr;
  writeFileSync(join(stage, 'build.log'), output);
  assert.equal(result.status, 0, output);
  assert.doesNotMatch(output, /\b(?:warning|error):/i);
  return join(stage, 'build/bin/game.elf');
}

// Locate the matching binutils beside the actual PS2Build compilers.
function inspect(stage, elf, features) {
  const has = name => features.includes(name);
  const out = join(stage, 'build');
  const commands = JSON.parse(readFileSync(join(out, 'compile_commands.json')));
  function tool(cpu, name, ...args) {
    const cc = commands.find(c => c.arguments.includes('-D_' + cpu)).arguments[0];
    assert.match(cc, /-gcc(\.exe)?$/);
    return execFileSync(cc.replace(/-gcc(\.exe)?$/, '-' + name + '$1'), args, {encoding: 'utf8'});
  }
  const symbols = (cpu, file) => new Map(tool(cpu, 'nm', '-S', '-t', 'd', file).trim().split(/\r?\n/)
    .map(s => s.trim().split(/\s+/)).map(parts => [parts.at(-1), parts.length === 4 ? Number(parts[1]) : 0]));
  const ee = symbols('EE', elf);
  const check = (table, enabled, ...keys) => {
    for (const key of keys) assert.equal(table.has(key), enabled, key);
  };
  check(ee, has('3d'), 'vu_init', 'draw_CodeStart', 'mesh_draw', 'chain', 'lists', 'built');
  check(ee, has('audio'), 'audio_init', 'samples');
  check(ee, has('music-stream'), 'audio_lock', 'streams', 'boot_pak_full_path');
  check(ee, has('skinning'), 'p2e_skin_palette', 'p2e_skin_vertices', 'mesh_skin_streams', 'skin_pool');
  check(ee, has('sectors'), 'sectors_begin', 'p2e_sectors_update', 'p2e_sector_loaded', 'p2e_pak_check_sector',
        'renderer_sector_upload', 'mesh_forget');
  check(ee, has('sectors') && has('music-stream'), 'audio_reader_lock');
  check(ee, has('particles'), 'p2e_particles_init', 'p2e_particles_memory', 'p2e_particles_streams');
  check(ee, has('particles') && has('3d'), 'mesh_particles');
  // A network client never simulates, so the linker drops what only an update
  // of the world reaches.
  if (!has('network'))
    check(ee, has('vehicles'), 'p2e_vehicles_init', 'p2e_vehicles_update', 'p2e_race_update', 'p2e_driver_controls',
          'p2e_chase_update');
  check(ee, has('save'), 'card_init', 'boot_load_card_modules', 'mcInit', 'g_libmc_internal_data');
  // Off, nothing of lwIP or the network modules is linked.
  check(ee, has('network'), 'network_init', 'p2e_netplay_frame', 'p2e_udp_open', 'lwip_sendto', 'ps2ipInit',
        'NetManInit', 'renderer_message', 'p2e_netparty_client_init');
  check(ee, has('network') && has('3d'), 'p2e_netarena_client_init', 'p2e_predict_show');
  assert.equal(commands.some(c => c.file.endsWith('.vcl')), has('3d'));
  assert.equal(existsSync(join(out, 'bin/p2audio.irx')), has('audio'));
  if (has('audio')) {
    const iop = symbols('IOP', join(out, 'obj/p2audio/p2audio.notiopmod.elf'));
    check(iop, has('music-stream'), 'reader_thread', 'voice_thread', 'slots', 'silence',
          'stream_init', 'CreateSema', 'open', 'lseek');
  }

  const expected = ['p2probe', 'iomanx', 'bdm', 'bdmfs_fatfs', 'usbd', 'usbmass_bd'];
  if (has('audio')) expected.push('libsd', 'p2audio');
  if (has('mmce')) expected.push('mmceman', 'sio2man', 'padman');
  if (has('mmce') && has('save')) expected.push('mcman', 'mcserv');
  if (has('network')) expected.push('dev9', 'netman', 'smap');
  const generated = readdirSync(join(out, 'generated')).filter(f => f.endsWith('_irx.c'));
  assert.deepEqual(generated.sort(), expected.map(m => m + '_irx.c').sort());
  const embedded = [...ee.keys()].filter(k => k.endsWith('_irx') && !k.startsWith('size_'));
  assert.deepEqual(embedded.sort(), expected.map(m => m + '_irx').sort());
  const irx = embedded.reduce((sum, k) => sum + ee.get(k), 0);
  const bss = Number(tool('EE', 'size', elf).trim().split('\n')[1].trim().split(/\s+/)[2]);
  const loads = tool('EE', 'readelf', '-W', '-l', elf).split('\n').filter(l => /^\s*LOAD\s/.test(l));
  assert.equal(loads.length, 1);
  const load = Number(loads[0].trim().split(/\s+/)[5]);
  assert(load > bss && bss > 0 && irx > 0);
  return {elf: statSync(elf).size, bss, load, irx};
}

// Same starter scene and scripts, removing content the selected features forbid.
// A short resident track brings up the audio service even in the full build.
function project(stage, features) {
  const demo = join(stage, 'demo');
  execFileSync(cook, ['new', demo, 'Features']);
  const manifest = join(demo, 'project.p2proj');
  const data = JSON.parse(readFileSync(manifest));
  const file = join(demo, data.startupScene);
  const scene = JSON.parse(readFileSync(file));
  scene.entities = scene.entities.filter(e => features.includes(e.components.transform2d ? '2d' : '3d'));
  if (features.includes('audio')) {
    scene.music = 'fee1000000000001';
    mkdirSync(join(demo, 'assets'), {recursive: true});
    writeFileSync(join(demo, 'assets/loop.wav'), wav(22050, 1, 70));
    writeFileSync(join(demo, 'assets/loop.wav.meta'), JSON.stringify({id: scene.music}));
  }
  writeFileSync(file, JSON.stringify(scene));
  writeFileSync(manifest, JSON.stringify({...data, features}));
  return manifest;
}

const rows = {};
for (const [name, features] of Object.entries(cases)) {
  const stage = join(root, name.padEnd(8, '_'));
  stageRuntime(stage);
  const manifest = project(stage, features);
  const elf = build(stage, manifest, name === 'default');
  const sizes = inspect(stage, elf, features);
  execFileSync(cook, ['cook', manifest, join(stage, 'build/bin/GAME.PAK')]);
  const text = await run({root: stage, elf}, name, /P2E heartbeat frame=120 .*frame_us=\d+/, 35);
  assert.doesNotMatch(text, /P2E (ERROR|CRASH|WARNING|card service unavailable)/);
  const frame = fields(text.match(/P2E heartbeat frame=120 .+/)[0]);
  assert(frame.updates > 60 && frame.pad && frame.textures);
  assert.equal(frame.vu > 0, features.includes('3d'));
  assert.equal(frame.triangles > 0, features.includes('3d'));
  assert.equal(frame.sprites > 0, features.includes('2d'));
  const perf = text.match(/P2E perf .+/g).at(-1);
  assert.equal(perf.includes('iop_free_bytes='), features.includes('audio'));
  assert.equal(perf.includes('stream_underruns='), features.includes('music-stream'));
  const sample = fields(text.match(/P2E mem .+/g).at(-1));
  assert(sample.iop_sample_frame >= 30 && sample.iop_free_bytes > 0);
  rows[name] = {...sizes, free: sample.iop_free_bytes, frame: sample.iop_sample_frame};
  console.log(name, rows[name]);
}
for (const key of ['bss', 'load', 'irx']) {
  assert.equal(rows.default[key], rows.full[key], key);
  assert.equal(rows.no2d[key], rows.full[key], key);
}
assert(rows.full.bss - rows.no3d.bss >= 204800);
assert(rows.full.bss - rows.silent.bss >= 16384);
assert(rows.full.bss - rows.resident.bss >= 8192);
assert(rows.full.bss > rows.nosave.bss);
assert(rows.full.bss - rows.noskin.bss >= 384 * 1024);
assert(rows.full.bss - rows.nosectors.bss >= 16384); // the reader's stack and its slot records
assert(rows.full.bss - rows.noparticle.bss >= 1024); // the corner table of the quads
assert.equal(rows.full.bss, rows.novehicle.bss); // vehicles are only in a scene's arena
assert(rows.full.load > rows.novehicle.load);
assert(rows.resident.free > rows.full.free);
// The network, which no case above has, with 3D and without. Built and inspected
// only: it needs a scene with two players, which tests/emulator/network.mjs runs.
for (const [name, features] of [['network', [...all, 'network']], ['network2d', ['2d', 'network']]]) {
  const stage = join(root, name + '_');
  stageRuntime(stage);
  const elf = build(stage, project(stage, features));
  rows[name] = inspect(stage, elf, features);
  console.log(name, rows[name]);
}
assert(rows.network.load > rows.full.load && rows.network.irx > rows.full.irx);
assert(rows.network2d.load > rows.only2d.load && rows.network2d.irx > rows.only2d.irx);
writeFileSync(join(root, 'sizes.json'), JSON.stringify(rows, null, 2));

// A card is present in run(). The disabled backend must still report NO_DEVICE.
const stage = join(root, 'requests'), demo = join(stage, 'demo');
cpSync('tests/emulator/saves', demo, {recursive: true});
const manifest = join(demo, 'project.p2proj');
writeFileSync(manifest, JSON.stringify({...JSON.parse(readFileSync(manifest)), version: 3, features: cases.only2d}));
stageRuntime(stage, demo);
const elf = build(stage, manifest);
execFileSync(cook, ['cook', manifest, join(stage, 'build/bin/GAME.PAK')]);
const text = await run({root: stage, elf}, 'requests', /P2E heartbeat frame=120 /, 35);
assert.doesNotMatch(text, /P2E (ERROR|CRASH|scripts unresolved)/);
assert.match(text, /P2E load slot=1 status=4\b/);
assert.match(text, /P2E save slot=1 status=4\b/);
console.log('PASS feature builds, symbols, IOP samples and script requests');
