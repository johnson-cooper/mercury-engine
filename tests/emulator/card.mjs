export function setIni(text, section, key, value) {
  const lines = text.split(/\r?\n/);
  let start = lines.indexOf(`[${section}]`);
  if (start < 0) { lines.push('', `[${section}]`); start = lines.length - 1; }
  for (let i = start + 1; i < lines.length && !lines[i].startsWith('['); i++) {
    if (lines[i].split('=')[0].trim() === key) { lines[i] = `${key} = ${value}`; return lines.join('\n'); }
  }
  lines.splice(start + 1, 0, `${key} = ${value}`);
  return lines.join('\n');
}

/** A folder card is unformatted until it has a superblock. Standard 8 MB card values. */
export function superblock() {
  const s = Buffer.alloc(0x2000);
  s.write('Sony PS2 Memory Card Format 1.2.0.0', 0);
  [[0x28, 512], [0x2a, 2], [0x2c, 16], [0x2e, 0xff00]].forEach(([at, v]) => s.writeUInt16LE(v, at));
  [[0x30, 8192], [0x34, 41], [0x38, 8135], [0x40, 1023], [0x44, 1022], [0x50, 8]]
    .forEach(([at, v]) => s.writeUInt32LE(v, at));
  s.fill(0xff, 0xd0, 0x150);
  s.writeUInt8(2, 0x150);
  s.writeUInt8(0x2b, 0x151);
  return s;
}
