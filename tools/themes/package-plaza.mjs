// Stage the optional editor and preset packs outside the matched update pair.
// The distribution is assembled from an allowlist, never a recursive copy.
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { mkdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { compactPack, openPack, pack, unpack } from '../../extras/plaza/studio/pack.mjs';

if (process.argv.length !== 3) throw Error('Usage: node tools/themes/package-plaza.mjs new-folder');
const output = resolve(process.argv[2]);
const source = new URL('../../extras/plaza/', import.meta.url);
const files = new Map();
const read = path => readFileSync(new URL(path, source));
const props = ['market', 'sky', 'night', 'sails', 'airship_cozy', 'wish_sky_lantern'];
const pngBytes = props.reduce((sum, name) => {
  return sum + statSync(new URL('../../data/images/plaza_' + name + '.png', import.meta.url)).size;
}, 0);
if (pngBytes > 160 * 1024) throw Error('Embedded scenes exceed the 160 KiB budget');

files.set('README.md', read('README.md'));
files.set('catalog.json', read('catalog.json'));
files.set('world-models.json', read('worlds/sources.json'));
let packBytes = 0;
const catalog = JSON.parse(files.get('catalog.json'));
if (catalog.length !== 6) throw Error('Expected six complete presets');
for (const { id } of catalog) {
  const path = 'packs/' + id + '/residents.lpr';
  if (!/^[a-z]+$/.test(id) || files.has(path)) throw Error('Invalid or repeated pack ID');
  const raw = read(path);
  const compact = await compactPack(unpack(raw));
  const decoded = await openPack(compact);
  if (Buffer.from(compact.subarray(0, 4)).toString('ascii') !== 'LPR3' || compact.length > 96 * 1024 || decoded.images.length !== 8 ||
      !raw.equals(pack(decoded.images, decoded.world, decoded.still))) {
    throw Error('Expected a lossless eight-person LPR3 pack within 96 KiB for ' + id);
  }
  packBytes += compact.length;
  files.set(path, compact);
}
mkdirSync(output);
try {
  const page = join(output, 'Plaza Studio.html');
  execFileSync(process.execPath, [fileURLToPath(new URL('build-plaza.mjs', import.meta.url)), page]);
  const html = readFileSync(page);
  if (html.length > 1024 * 1024) throw Error('Studio exceeds the 1 MiB budget');
  for (const [path, bytes] of files) {
    const target = join(output, path);
    mkdirSync(dirname(target), { recursive: true });
    writeFileSync(target, bytes, { flag: 'wx' });
    if (!readFileSync(target).equals(bytes)) throw Error('Write failed for ' + path);
  }
  files.set('Plaza Studio.html', html);
  const sums = [...files.keys()].sort().map(name =>
    createHash('sha256').update(files.get(name)).digest('hex') + '  ' + name + '\n');
  writeFileSync(join(output, 'SHA256SUMS'), sums.join(''), { flag: 'wx' });
  console.log('Verified', pngBytes, 'embedded PNG bytes,', html.length, 'Studio bytes,', packBytes, 'preset bytes');
} catch (error) {
  rmSync(output, { recursive: true, force: true });
  throw error;
}
