// The test character of skeletal animation: a figure of tubes on 32 joints with
// three clips, made from nothing but this file.
//
//   node tests/fixtures/skin/generate.mjs <out.gltf> [vertices]
//
// `vertices` is 1008 (the committed character.gltf), 4032 or 12288: what the
// cooked mesh holds. It has on purpose what an importer must cope with: an
// armature with a uniform scale, a node between two joints that is no joint, a
// transform on the skinned node (which glTF says to ignore), keys off the 30 Hz
// grid, step and cubic spline channels and a scale channel that never changes.
import { writeFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const SCALE = 0.5; // of the armature node; joint offsets inside it are doubled

// name, parent, position in the model, tube radius, colour
const skeleton = [];
const joint = (name, parent, position, radius, color) =>
  skeleton.push({ name, parent, position, radius, color }) - 1;
const body = [0.20, 0.45, 0.85, 1], skin = [0.95, 0.75, 0.55, 1], arm = [0.85, 0.35, 0.20, 1],
  leg = [0.25, 0.25, 0.30, 1], tip = [0.95, 0.90, 0.20, 1];

const hips = joint('hips', -1, [0, 1.0, 0], 0.15, body);
const spine = joint('spine', hips, [0, 1.15, 0], 0.14, body);
const chest = joint('chest', spine, [0, 1.35, 0], 0.17, body);
const neck = joint('neck', chest, [0, 1.55, 0], 0.06, skin);
const head = joint('head', neck, [0, 1.65, 0], 0.13, skin);
const antenna = joint('antenna0', head, [0, 1.85, 0], 0.02, tip);
joint('antenna1', antenna, [0, 1.95, 0], 0.018, tip);
joint('antenna2', antenna + 1, [0, 2.02, 0], 0.03, tip);
for (const [side, s] of [['L', 1], ['R', -1]]) {
  const shoulder = joint('shoulder' + side, chest, [0.1 * s, 1.48, 0], 0.07, arm);
  const upper = joint('upperArm' + side, shoulder, [0.22 * s, 1.48, 0], 0.065, arm);
  const fore = joint('foreArm' + side, upper, [0.48 * s, 1.48, 0], 0.055, arm);
  const hand = joint('hand' + side, fore, [0.72 * s, 1.48, 0], 0.05, skin);
  const finger = joint('finger' + side, hand, [0.82 * s, 1.48, 0], 0.028, skin);
  joint('fingerTip' + side, finger, [0.88 * s, 1.48, 0], 0.022, skin);
  joint('thumb' + side, hand, [0.76 * s, 1.47, 0.05], 0.024, skin);
}
for (const [side, s] of [['L', 1], ['R', -1]]) {
  const thigh = joint('thigh' + side, hips, [0.11 * s, 0.97, 0], 0.085, leg);
  const shin = joint('shin' + side, thigh, [0.12 * s, 0.54, 0], 0.07, leg);
  const foot = joint('foot' + side, shin, [0.12 * s, 0.11, 0], 0.06, leg);
  joint('toe' + side, foot, [0.12 * s, 0.05, 0.14], 0.045, tip);
}
const tail = joint('tail0', hips, [0, 0.98, -0.12], 0.05, tip);
joint('tail1', tail, [0, 0.9, -0.34], 0.035, tip);

const sub = (a, b) => a.map((v, i) => v - b[i]);
const add = (a, b) => a.map((v, i) => v + b[i]);
const times = (a, k) => a.map((v) => v * k);
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const unit = (a) => times(a, 1 / Math.hypot(...a));

// Where each joint's tube ends: its first child, or a stub onwards.
const tubes = skeleton.map((j, i) => {
  const child = skeleton.findIndex((c) => c.parent === i);
  if (child >= 0) return { end: skeleton[child].position, child };
  const onwards = unit(sub(j.position, skeleton[j.parent].position));
  return { end: add(j.position, times(onwards, 0.07)), child: -1 };
});

function geometry(vertices) {
  const sides = vertices === 1008 ? 4 : 8;
  const rings = vertices / (6 * sides);
  if (!Number.isInteger(rings) || rings < skeleton.length) throw new Error(`cannot make ${vertices} vertices`);
  const out = { positions: [], normals: [], uvs: [], colors: [], joints: [], weights: [], indices: [] };
  for (let i = 0; i < skeleton.length; i++) {
    const j = skeleton[i], { end, child } = tubes[i];
    const bands = Math.floor(rings / skeleton.length) + (i < rings % skeleton.length ? 1 : 0);
    const axis = unit(sub(end, j.position));
    const u = unit(cross(Math.abs(axis[1]) < 0.9 ? [0, 1, 0] : [1, 0, 0], axis));
    const v = cross(axis, u);
    const base = out.positions.length / 3;
    for (let ring = 0; ring <= bands; ring++) {
      const f = ring / bands;
      const centre = add(j.position, times(sub(end, j.position), f));
      // Half and half at a joint, its own bone alone in the middle half.
      let other = i, share = 0;
      if (f < 0.25 && j.parent >= 0) [other, share] = [j.parent, 0.5 * (1 - 4 * f)];
      else if (f > 0.75 && child >= 0) [other, share] = [child, 0.5 * (4 * f - 3)];
      for (let side = 0; side <= sides; side++) {
        const angle = (side % sides) / sides * 2 * Math.PI;
        const normal = add(times(u, Math.cos(angle)), times(v, Math.sin(angle)));
        out.positions.push(...add(centre, times(normal, j.radius)));
        out.normals.push(...normal);
        out.uvs.push(side / sides, f);
        out.colors.push(...j.color);
        out.joints.push(i, other, 0, 0);
        out.weights.push(1 - share, share, 0, 0);
      }
    }
    for (let ring = 0; ring < bands; ring++) {
      for (let side = 0; side < sides; side++) {
        const a = base + ring * (sides + 1) + side, b = a + sides + 1;
        out.indices.push(a, a + 1, b + 1, a, b + 1, b);
      }
    }
  }
  return out;
}

const about = (axis, degrees) => {
  const half = degrees * Math.PI / 360;
  return [...times(axis, Math.sin(half)), Math.cos(half)];
};
const mul = (a, b) => [
  a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
  a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
  a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
  a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
const X = [1, 0, 0], Y = [0, 1, 0], Z = [0, 0, 1];
const index = (name) => skeleton.findIndex((j) => j.name === name);
const offset = (i) => times(sub(skeleton[i].position, i ? skeleton[skeleton[i].parent].position : [0, 0, 0]), 1 / SCALE);

// A clip is a list of channels: joint name, path, key times and values.
function clips() {
  const turn = (name, keys, how = 'LINEAR') => ({ name, path: 'rotation', how, times: keys.map((k) => k[0]), values: keys.map((k) => k[1]) });
  const move = (name, keys) => ({
    name, path: 'translation', how: 'LINEAR', times: keys.map((k) => k[0]),
    values: keys.map((k) => add(offset(index(name)), times(k[1], 1 / SCALE))),
  });
  const down = (side, degrees) => about(Z, side === 'L' ? -degrees : degrees); // an arm out along x
  const idle = [];
  idle.push(turn('chest', [[0, about(X, 0)], [1.0, about(X, 4)], [2.0, about(X, 0)]]));
  idle.push(turn('head', [[0, about(Y, -12)], [1.0, about(Y, 12)], [2.0, about(Y, -12)]]));
  for (const side of ['L', 'R']) idle.push(turn('upperArm' + side, [[0, down(side, 72)], [1.0, down(side, 66)], [2.0, down(side, 72)]]));
  idle.push(turn('tail0', [[0, about(Y, -25)], [1.0, about(Y, 25)], [2.0, about(Y, -25)]]));

  const walk = [];
  for (const [side, s] of [['L', 1], ['R', -1]]) {
    walk.push(turn('thigh' + side, [[0, about(X, 35 * s)], [0.5, about(X, -35 * s)], [1.0, about(X, 35 * s)]]));
    walk.push(turn('shin' + side, [[0, about(X, s > 0 ? 5 : 55)], [0.23, about(X, 10)], [0.5, about(X, s > 0 ? 55 : 5)],
      [0.77, about(X, 10)], [1.0, about(X, s > 0 ? 5 : 55)]]));
    walk.push(turn('upperArm' + side, [[0, mul(about(X, -30 * s), down(side, 75))], [0.5, mul(about(X, 30 * s), down(side, 75))],
      [1.0, mul(about(X, -30 * s), down(side, 75))]]));
    walk.push(turn('foreArm' + side, [[0, about(Y, side === 'L' ? -20 : 20)], [1.0, about(Y, side === 'L' ? -20 : 20)]]));
  }
  walk.push(move('hips', [[0, [0, 0, 0]], [0.23, [0, 0.05, 0]], [0.5, [0, 0, 0]], [0.77, [0, 0.05, 0]], [1.0, [0, 0, 0]]]));
  walk.push(turn('toeL', [[0, about(X, -20)], [0.5, about(X, 20)], [1.0, about(X, -20)]], 'STEP'));
  // Cubic spline: in tangent, value, out tangent for every key.
  const still = [0, 0, 0, 0];
  walk.push({
    name: 'head', path: 'rotation', how: 'CUBICSPLINE', times: [0, 0.5, 1.0],
    values: [still, about(Z, -10), still, still, about(Z, 10), still, still, about(Z, -10), still],
  });
  walk.push({ name: 'chest', path: 'scale', how: 'LINEAR', times: [0, 1.0], values: [[1, 1, 1], [1, 1, 1]] });

  const wave = [];
  wave.push(turn('upperArmL', [[0, down('L', 72)], [1.5, down('L', 72)]]));
  wave.push(turn('upperArmR', [[0, down('R', 72)], [0.3, down('R', -55)], [1.2, down('R', -55)], [1.5, down('R', 72)]]));
  wave.push(turn('foreArmR', [[0, about(Z, 0)], [0.3, about(Z, -30)], [0.45, about(Z, 20)], [0.6, about(Z, -30)],
    [0.75, about(Z, 20)], [0.9, about(Z, -30)], [1.2, about(Z, 0)], [1.5, about(Z, 0)]]));
  wave.push(turn('chest', [[0, about(Y, 0)], [0.6, about(Y, 18)], [1.5, about(Y, 0)]]));
  return [['idle', idle], ['walk', walk], ['wave', wave]];
}

export function character(vertices = 1008) {
  const mesh = geometry(vertices);
  const chunks = [], views = [], accessors = [];
  let length = 0;
  const accessor = (data, type, componentType, extra = {}) => {
    const Array = componentType === 5126 ? Float32Array : componentType === 5125 ? Uint32Array : Uint8Array;
    const bytes = Buffer.from(new Array(data).buffer);
    const padded = Buffer.alloc((bytes.length + 3) & ~3);
    bytes.copy(padded);
    views.push({ buffer: 0, byteOffset: length, byteLength: bytes.length });
    chunks.push(padded);
    length += padded.length;
    const size = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 }[type];
    accessors.push({ bufferView: views.length - 1, componentType, count: data.length / size, type, ...extra });
    return accessors.length - 1;
  };
  const bounds = (data, size) => ({
    min: Array.from({ length: size }, (_, k) => Math.fround(Math.min(...data.filter((_, i) => i % size === k)))),
    max: Array.from({ length: size }, (_, k) => Math.fround(Math.max(...data.filter((_, i) => i % size === k)))),
  });

  // Nodes: 0 the armature, then the joints, the node between a forearm and its
  // hand, and the skinned mesh.
  const nodeOf = (i) => i + 1;
  const nodes = [{ name: 'Armature', scale: [SCALE, SCALE, SCALE], children: [nodeOf(hips)] }];
  skeleton.forEach((j, i) => nodes.push({ name: j.name, translation: offset(i), children: [] }));
  skeleton.forEach((j, i) => { if (j.parent >= 0) nodes[nodeOf(j.parent)].children.push(nodeOf(i)); });
  for (const side of ['L', 'R']) {
    const fore = nodeOf(index('foreArm' + side)), hand = nodeOf(index('hand' + side));
    const half = times(nodes[hand].translation, 0.5);
    nodes[hand].translation = half;
    const between = nodes.push({ name: 'wrist' + side, translation: half, children: [hand] }) - 1;
    nodes[fore].children = nodes[fore].children.map((c) => (c === hand ? between : c));
  }
  for (const node of nodes) if (node.children && !node.children.length) delete node.children;
  const meshNode = nodes.push({ name: 'Body', mesh: 0, skin: 0, translation: [3, 0, 0] }) - 1;

  // Joint order in the skin is deliberately not parents-first.
  const order = skeleton.map((_, i) => i).reverse();
  const inverse = order.flatMap((i) => {
    const p = skeleton[i].position, k = 1 / SCALE;
    return [k, 0, 0, 0, 0, k, 0, 0, 0, 0, k, 0, -p[0] * k, -p[1] * k, -p[2] * k, 1];
  });
  const joints = mesh.joints.map((j, at) => (at % 4 < 2 ? order.indexOf(j) : 0));

  const primitive = {
    attributes: {
      POSITION: accessor(mesh.positions, 'VEC3', 5126, bounds(mesh.positions, 3)),
      NORMAL: accessor(mesh.normals, 'VEC3', 5126),
      TEXCOORD_0: accessor(mesh.uvs, 'VEC2', 5126),
      COLOR_0: accessor(mesh.colors, 'VEC4', 5126),
      JOINTS_0: accessor(joints, 'VEC4', 5121),
      WEIGHTS_0: accessor(mesh.weights, 'VEC4', 5126),
    },
    indices: accessor(mesh.indices, 'SCALAR', 5125),
  };
  const animations = clips().map(([name, channels]) => ({
    name,
    samplers: channels.map((c) => ({
      input: accessor(c.times, 'SCALAR', 5126, bounds(c.times, 1)),
      output: accessor(c.values.flat(), c.path === 'rotation' ? 'VEC4' : 'VEC3', 5126),
      interpolation: c.how,
    })),
    channels: channels.map((c, i) => ({ sampler: i, target: { node: nodeOf(index(c.name)), path: c.path } })),
  }));
  const skins = [{ joints: order.map(nodeOf), inverseBindMatrices: accessor(inverse, 'MAT4', 5126) }];
  const buffer = Buffer.concat(chunks);
  return {
    asset: { version: '2.0', generator: 'tests/fixtures/skin/generate.mjs' },
    scene: 0,
    scenes: [{ nodes: [0, meshNode] }],
    nodes,
    meshes: [{ primitives: [primitive] }],
    skins,
    animations,
    accessors,
    bufferViews: views,
    buffers: [{ byteLength: buffer.length, uri: 'data:application/octet-stream;base64,' + buffer.toString('base64') }],
  };
}

if (import.meta.url === pathToFileURL(process.argv[1] ?? '').href) {
  const [out, vertices = '1008'] = process.argv.slice(2);
  if (!out) throw new Error('usage: generate.mjs <out.gltf> [1008|4032|12288]');
  writeFileSync(out, JSON.stringify(character(Number(vertices))) + '\n');
}
