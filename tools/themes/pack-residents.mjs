// Node 22.2+, ImageMagick 7. Use original static PNG artwork from local disk.
// node tools/themes/pack-residents.mjs --output residents.lpr visitor.png [more.png ...]
// Fit the entire source proportionally within 64x90, center horizontally,
// bottom-align, then pad six transparent rows below the feet. No cropping.
import { spawnSync } from 'node:child_process';
import {
  closeSync, fstatSync, linkSync, lstatSync, openSync, readSync, realpathSync,
  renameSync, unlinkSync, writeFileSync,
} from 'node:fs';
import { randomUUID } from 'node:crypto';
import { basename, dirname, join, resolve } from 'node:path';
import { crc32 } from 'node:zlib';
import { compactPack, pack } from '../../extras/plaza/studio/pack.mjs';

const usage = 'Usage: node tools/themes/pack-residents.mjs [--force] [--compact] --output residents.lpr [--] PNG [PNG ...] (1–8 files)';
const signature = Buffer.from('89504e470d0a1a0a', 'hex');
const tgaHeader = Buffer.from('000002000000000000000000400060002028', 'hex');
const pixelBytes = 64 * 96 * 4;
const maxBytes = 16 * 1024 * 1024;

function argumentsFor(args) {
  let output, force = false, compact = false, pathsOnly = false;
  const inputs = [];
  for (let i = 0; i < args.length; ++i) {
    const arg = args[i];
    if (!pathsOnly && arg === '--') pathsOnly = true;
    else if (!pathsOnly && arg === '--compact' && !compact) compact = true;
    else if (!pathsOnly && arg === '--force' && !force) force = true;
    else if (!pathsOnly && arg === '--output' && !output) {
      output = args[++i];
      if (!output || output.startsWith('-')) throw new Error(usage);
    } else if (!pathsOnly && arg.startsWith('-')) throw new Error(usage);
    else inputs.push(arg);
  }
  if (!output || !inputs.length || inputs.length > 8) throw new Error(usage);
  const dest = resolve(output);
  return { output: join(realpathSync(dirname(dest)), basename(dest)), inputs, force, compact };
}

// Validate the container before invoking the decoder. In particular, libpng
// may otherwise silently use only the first frame of an APNG.
function checkPng(bytes) {
  if (!bytes.subarray(0, 8).equals(signature)) throw new Error('Expected a PNG file');
  let data = false;
  for (let pos = 8; pos + 12 <= bytes.length;) {
    const length = bytes.readUInt32BE(pos);
    const end = pos + 8 + length;
    if (end + 4 > bytes.length || bytes.readUInt32BE(end) !== crc32(bytes.subarray(pos + 4, end))) {
      throw new Error('Damaged PNG chunk');
    }
    const name = bytes.toString('latin1', pos + 4, pos + 8);
    if (pos === 8) {
      if (name !== 'IHDR' || length !== 13) throw new Error('Invalid PNG header');
      const width = bytes.readUInt32BE(16), height = bytes.readUInt32BE(20);
      if (!width || !height || width > 4096 || height > 4096 || width * height > 8388608) {
        throw new Error('PNG dimensions must be ≤4096 per side and ≤8,388,608 pixels');
      }
    } else if (name === 'IHDR') throw new Error('Duplicate PNG header');
    if (['acTL', 'fcTL', 'fdAT'].includes(name)) throw new Error('Animated PNGs are unsupported');
    if (name === 'IDAT') data = true;
    if (name === 'IEND') {
      if (!length && data && end + 4 === bytes.length) return;
      break;
    }
    pos = end + 4;
  }
  throw new Error('Incomplete PNG or trailing bytes');
}

function render(filename, current) {
  const source = realpathSync(filename);
  if (!lstatSync(source).isFile()) throw new Error('Expected a regular PNG file');
  const fd = openSync(source, 'r');
  let bytes;
  try {
    const stat = fstatSync(fd);
    if (!stat.isFile() || !stat.size || stat.size > maxBytes) throw new Error('Expected a nonempty PNG ≤16 MiB');
    if (current && current.dev === stat.dev && current.ino === stat.ino) throw new Error('Output cannot replace an input');
    bytes = Buffer.alloc(stat.size);
    let offset = 0;
    while (offset < bytes.length) {
      const count = readSync(fd, bytes, offset, bytes.length - offset, null);
      if (!count) break;
      offset += count;
    }
    if (offset !== stat.size || fstatSync(fd).size !== stat.size) throw new Error('Input changed while reading');
  } finally {
    closeSync(fd);
  }
  checkPng(bytes);
  // Neither a shell nor ImageMagick parses the input filename. Pin the
  // decoder and bound resources even if the PNG is corrupt.
  const result = spawnSync('magick', [
    '-regard-warnings', '-limit', 'thread', '1', '-limit', 'memory', '512MiB',
    '-limit', 'map', '0', '-limit', 'disk', '0', 'png:-', '+repage', '-colorspace', 'sRGB',
    '-alpha', 'on', '-background', 'none', '-resize', '64x90', '-gravity', 'South',
    '-extent', '64x90', '-gravity', 'North', '-extent', '64x96', '-depth', '8', 'bgra:-',
  ], { input: bytes, timeout: 15000, maxBuffer: 65536 });
  if (result.error) throw result.error;
  if (result.status !== 0 || result.stdout.length !== pixelBytes) {
    throw new Error('ImageMagick could not decode this PNG');
  }
  if (!result.stdout.some((byte, i) => i % 4 === 3 && byte)) throw new Error('Artwork is fully transparent');
  return Buffer.concat([tgaHeader, result.stdout]);
}

async function build({ inputs, output, force, compact }) {
  const current = lstatSync(output, { throwIfNoEntry: false });
  if (current && !current.isFile()) throw new Error('Output must be a regular file, not a link or directory');
  if (current && !force) throw new Error('Output exists. Use --force to replace it');
  const images = inputs.map(file => {
    try { return render(file, current); }
    catch (error) { throw new Error(JSON.stringify(file) + ' — ' + error.message); }
  });
  const bytes = compact ? await compactPack(images) : pack(images);
  const temporary = join(dirname(output), '.residents-' + randomUUID() + '.tmp');
  const fd = openSync(temporary, 'wx', 0o600);
  try {
    try { writeFileSync(fd, bytes); }
    finally { closeSync(fd); }
    if (force) renameSync(temporary, output);
    else linkSync(temporary, output); // atomic no-clobber publication on the Mac
  } finally {
    if (lstatSync(temporary, { throwIfNoEntry: false })) unlinkSync(temporary);
  }
  console.log('Packed ' + inputs.length + ' visitor(s) into ' + output);
}

try {
  await build(argumentsFor(process.argv.slice(2)));
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
