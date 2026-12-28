// Host-only fixtures are original solid shapes. Neither ROMs nor console files are needed.
import assert from 'node:assert/strict';
import { execFileSync, spawnSync } from 'node:child_process';
import { linkSync, mkdtempSync, readFileSync, readdirSync, rmSync, symlinkSync, truncateSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { crc32, inflateSync } from 'node:zlib';

const cli = fileURLToPath(new URL('../tools/themes/pack-residents.mjs', import.meta.url));
const root = mkdtempSync(join(tmpdir(), 'launchiine-residents-'));
const output = 'residents.lpr';
const file = name => join(root, name);
const read = () => readFileSync(file(output));
const save = (name, bytes) => writeFileSync(file(name), bytes);
const image = (size, color) => execFileSync('magick', ['-size', size, 'xc:' + color, '-strip', 'png32:-']);
const run = (args, error) => {
  const result = spawnSync(process.execPath, [cli, ...args], { cwd: root, encoding: 'utf8', timeout: 15000 });
  assert.ifError(result.error);
  assert.equal(result.status, error ? 1 : 0, result.stderr);
  if (error) assert.match(result.stderr, error);
};
const args = ['--output', output];
const force = ['--force', ...args];
const frameSize = 18 + 64 * 96 * 4;
const frame = (pack, i) => pack.subarray(12 + i * frameSize, 12 + (i + 1) * frameSize);
const pixel = (frame, x, y) => frame.readUInt32BE(18 + 4 * (64 * y + x));

function check(pack, count) {
  assert.equal(pack.length, 12 + count * frameSize);
  assert.equal(pack.toString('ascii', 0, 4), 'LPR1');
  assert.equal(pack.readUInt32BE(4), count);
  assert.equal(pack.readUInt32BE(8), crc32(pack.subarray(12)));
  for (let i = 0; i < count; ++i) {
    const tga = frame(pack, i);
    assert.deepEqual([...tga.subarray(0, 18)], [0,0,2,0,0,0,0,0,0,0,0,0,64,0,96,0,32,40]);
    for (let y = 90; y < 96; ++y) {
      for (let x = 0; x < 64; ++x) assert.equal(pixel(tga, x, y) & 255, 0);
    }
  }
}

function changedChunk(png, name, edit) {
  const bytes = Buffer.from(png);
  const start = bytes.indexOf(name);
  assert.ok(start >= 12);
  const end = start + 4 + bytes.readUInt32BE(start - 4);
  edit(bytes, start);
  bytes.writeUInt32BE(crc32(bytes.subarray(start, end)), end);
  return bytes;
}

try {
  const wide = 'visitor;touch INJECTED;.png', tall = '-tall.png';
  const png = image('80x40', '#ff000080');
  save(wide, png);
  save(tall, image('12x36', '#1133ff'));
  run([...args, wide]);
  const initial = read();
  check(initial, 1);
  assert.equal(pixel(frame(initial, 0), 32, 57) & 255, 0);
  assert.equal(pixel(frame(initial, 0), 0, 58), 0x0000ff80);
  assert.equal(pixel(frame(initial, 0), 63, 89), 0x0000ff80);
  assert.ok(!readdirSync(root).includes('INJECTED'));
  run([...args, wide], /exists/);
  run([...force, '--', wide, tall, wide, tall, wide, tall, wide, tall]);
  const eight = read();
  check(eight, 8);
  for (let i = 0; i < 8; i += 2) {
    assert.deepEqual(frame(eight, i), frame(initial, 0));
    const second = frame(eight, i + 1);
    assert.equal(pixel(second, 16, 0) & 255, 0);
    assert.equal(pixel(second, 17, 0), 0xff3311ff);
    assert.equal(pixel(second, 46, 89), 0xff3311ff);
    assert.equal(pixel(second, 47, 89) & 255, 0);
  }
  run(['--compact', '--output', 'small.lpr', '--', wide, tall, wide, tall, wide, tall, wide, tall]);
  const compact = readFileSync(file('small.lpr'));
  assert.equal(compact.toString('ascii', 0, 4), 'LPR3');
  assert.deepEqual(inflateSync(compact.subarray(16)), eight.subarray(12));
  run(['--compact', '--compact', ...force, wide], /Usage/);
  run([], /Usage/);
  run(force, /Usage/);
  run([...force, ...Array(9).fill(wide)], /Usage/);
  run([...force, '--unknown'], /Usage/);
  run([...force, 'missing.png'], /ENOENT/);
  run([...force, '.'], /regular/);
  run(['--force', '--output', wide, wide], /replace an input/);
  linkSync(file(wide), file('hardlink'));
  run(['--force', '--output', 'hardlink', wide], /replace an input/);
  symlinkSync(output, file('alias'));
  run(['--force', '--output', 'alias', wide], /regular/);
  const bad = (bytes, error) => {
    save('bad.png', bytes);
    run([...force, wide, 'bad.png'], error);
    assert.deepEqual(read(), eight);
  };
  bad(Buffer.from('not an image'), /Expected a PNG/);
  bad(image('20x20', 'none'), /transparent/);
  bad(png.subarray(0, -1), /PNG/);
  bad(Buffer.concat([png, png]), /trailing/);
  const corrupt = Buffer.from(png);
  corrupt[23] ^= 1;
  bad(corrupt, /Damaged/);
  for (const [w, h] of [[0, 1], [4097, 1], [1, 4097], [3000, 3000]]) {
    bad(changedChunk(png, 'IHDR', (b, s) => {
      b.writeUInt32BE(w, s + 4);
      b.writeUInt32BE(h, s + 8);
    }), /dimensions/);
  }
  for (const type of ['acTL', 'fcTL', 'fdAT']) {
    bad(changedChunk(png, 'IDAT', (b, s) => b.write(type, s)), /Animated/);
  }
  bad(changedChunk(png, 'IDAT', (b, s) => b.writeUInt16BE(0, s + 4)), /decode/);
  truncateSync(file('bad.png'), 16 * 1024 * 1024 + 1);
  run([...force, 'bad.png'], /16 MiB/);
  assert.deepEqual(read(), eight);
  assert.deepEqual(readFileSync(file(wide)), png);
  assert.ok(!readdirSync(root).some(name => name.endsWith('.tmp')));
  console.log('Residents PASS (1 and 8 frames, BGRA, CRC, scaling, alpha, padding, input bounds, invalid PNGs, safe replacement)');
} finally {
  rmSync(root, { recursive: true, force: true });
}
