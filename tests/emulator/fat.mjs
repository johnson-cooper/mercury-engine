// Disk images for PCSX2's emulated USB stick.
import {writeFileSync} from 'node:fs';

/** A 32 MiB MBR disk with one FAT16 partition holding /P2E/<files> (8.3 names). */
export function fatImage(path, files) {
  const SECTOR = 512, START = 2048, TOTAL = 65536, PER_CLUSTER = 4, FAT_SECTORS = 64, ROOT_SECTORS = 32;
  const image = Buffer.alloc((START + TOTAL) * SECTOR);
  image.writeUInt8(0x06, 446 + 4);
  image.writeUInt32LE(START, 446 + 8);
  image.writeUInt32LE(TOTAL, 446 + 12);
  image.writeUInt16LE(0xaa55, 510);
  const boot = image.subarray(START * SECTOR);
  boot.set([0xeb, 0x3c, 0x90]);
  boot.write('P2ETEST ', 3);
  boot.writeUInt16LE(SECTOR, 11);
  boot.writeUInt8(PER_CLUSTER, 13);
  boot.writeUInt16LE(1, 14);
  boot.writeUInt8(2, 16);
  boot.writeUInt16LE(ROOT_SECTORS * 16, 17);
  boot.writeUInt8(0xf8, 21);
  boot.writeUInt16LE(FAT_SECTORS, 22);
  boot.writeUInt32LE(START, 28);
  boot.writeUInt32LE(TOTAL, 32);
  boot.writeUInt8(0x29, 38);
  boot.write('P2E TEST   FAT16   ', 43);
  boot.writeUInt16LE(0xaa55, 510);
  const fat = boot.subarray(SECTOR, (1 + FAT_SECTORS) * SECTOR);
  fat.writeUInt16LE(0xfff8, 0);
  fat.writeUInt16LE(0xffff, 2);
  const rootDir = boot.subarray((1 + 2 * FAT_SECTORS) * SECTOR);
  const data = rootDir.subarray(ROOT_SECTORS * SECTOR);
  let next = 2;
  function allocate(bytes) {
    const count = Math.max(1, Math.ceil(bytes.length / (PER_CLUSTER * SECTOR)));
    const first = next;
    for (let i = 0; i < count; ++i, ++next) fat.writeUInt16LE(i + 1 < count ? next + 1 : 0xffff, next * 2);
    bytes.copy(data, (first - 2) * PER_CLUSTER * SECTOR);
    return first;
  }
  function entry(name, attribute, cluster, size) {
    const [base, extension = ''] = name.split('.');
    const e = Buffer.alloc(32);
    e.write(base.padEnd(8) + extension.padEnd(3), 0);
    e.writeUInt8(attribute, 11);
    e.writeUInt16LE(cluster, 26);
    e.writeUInt32LE(size, 28);
    return e;
  }
  const directory = next;
  const listing = Buffer.alloc(PER_CLUSTER * SECTOR);
  allocate(listing);
  entry('.', 0x10, directory, 0).copy(listing, 0);
  entry('..', 0x10, 0, 0).copy(listing, 32);
  files.forEach(([name, bytes], i) => entry(name, 0x20, allocate(bytes), bytes.length).copy(listing, 64 + i * 32));
  listing.copy(data, (directory - 2) * PER_CLUSTER * SECTOR);
  entry('P2E', 0x10, directory, 0).copy(rootDir, 0);
  fat.copy(boot, (1 + FAT_SECTORS) * SECTOR);
  writeFileSync(path, image);
}
