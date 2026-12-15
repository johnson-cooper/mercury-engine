import {cpSync, existsSync, readdirSync, readFileSync} from 'node:fs';
import {join} from 'node:path';

// Stage sources only. The caller supplies ps2.yaml and any test wrappers.
export function stageRuntime(stage, project) {
  const scripts = project && join(project, 'scripts');
  const custom = scripts && existsSync(scripts) && readdirSync(scripts).some(name => name.endsWith('.c'));
  cpSync(custom ? scripts : 'runtime/scripts', join(stage, 'scripts'), {recursive: true});
  for (const dir of ['common', 'ps2/ee', 'ps2/iop'])
    cpSync(join('runtime', dir), join(stage, dir), {recursive: true});
}

// Reference transformation for editor exports. Input is the resolved list
// from project.p2proj. Leave the unmodified template usable by legacy builds.
export function featureYaml(features) {
  const names = ['2d', '3d', 'audio', 'music-stream', 'save', 'mmce'];
  const has = name => features.includes(name);
  for (const name of features)
    if (!names.includes(name)) throw new Error('Unknown feature ' + name);
  if (has('music-stream') && !has('audio')) throw new Error('music-stream requires audio');

  const defines = names.map(name => {
    const key = name === 'mmce' ? 'P2E_MMCE' : 'P2E_FEATURE_' + name.toUpperCase().replace('-', '_');
    return key + '=' + Number(has(name));
  });
  const modules = ['p2probe', 'iomanx', 'bdm', 'bdmfs_fatfs', 'usbd', 'usbmass_bd'];
  if (has('audio')) modules.unshift('libsd', 'p2audio');
  if (has('mmce')) {
    modules.push('sio2man', 'padman');
    if (has('save')) modules.push('mcman', 'mcserv');
    modules.push('mmceman');
  }

  let yaml = readFileSync('runtime/ps2/staged.yaml', 'utf8').replaceAll('\r\n', '\n');
  for (const token of ['debug: true', 'embed_irx: [', 'ps2/ee/*.vcl, ', 'mc, ',
                       '  - name: p2audio\n', ', ps2/iop/stream.c', ', ioman, sysclib'])
    if (!yaml.includes(token)) throw new Error('Update featureYaml for staged.yaml: ' + token);
  yaml = yaml.replace('debug: true', 'debug: true\n    defines: [' + defines.join(', ') + ']')
             .replace(/embed_irx: .*/, 'embed_irx: [' + modules.join(', ') + ']');
  if (!has('3d')) yaml = yaml.replace('ps2/ee/*.vcl, ', '');
  if (!has('save')) yaml = yaml.replace('mc, ', '');
  if (!has('audio')) return yaml.slice(0, yaml.indexOf('  - name: p2audio\n'));
  if (!has('music-stream')) yaml = yaml.replace(', ps2/iop/stream.c', '').replace(', ioman, sysclib', '');
  return yaml.replace('  - name: p2audio\n',
    '  - name: p2audio\n    defines: [P2E_FEATURE_MUSIC_STREAM=' + Number(has('music-stream')) + ']\n');
}
