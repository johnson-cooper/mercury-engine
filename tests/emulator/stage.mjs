import {cpSync, existsSync, readdirSync} from 'node:fs';
import {join} from 'node:path';

// Stage sources only. The caller supplies ps2.yaml and any test wrappers.
export function stageRuntime(stage, project) {
  const scripts = project && join(project, 'scripts');
  const custom = scripts && existsSync(scripts) && readdirSync(scripts).some(name => name.endsWith('.c'));
  cpSync(custom ? scripts : 'runtime/scripts', join(stage, 'scripts'), {recursive: true});
  // The network sources are compiled only by a build file that names them.
  for (const dir of ['common', 'ps2/ee', 'ps2/iop', 'ps2/net', 'net/include', 'net/src'])
    cpSync(join('runtime', dir), join(stage, dir), {recursive: true});
}
