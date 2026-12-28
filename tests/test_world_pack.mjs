// Hand-build LPR2 fixtures independently of the browser codec.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { crc32 } from 'node:zlib';
import { pack, readPack, unpack } from '../extras/plaza/studio/pack.mjs';

const legacy = readFileSync(new URL('../extras/plaza/packs/town/residents.lpr', import.meta.url));
const stride = 24594;
assert.equal(legacy.length, 196764);
const eight = unpack(legacy);
assert.deepEqual(readPack(legacy), { images: eight, world: 0, still: false });
assert.deepEqual(Buffer.from(pack(eight)), legacy);

function sign(bytes) {
  bytes.writeUInt32BE(crc32(bytes.subarray(12)), 8);
  return bytes;
}
function fixture(count, world, still) {
  const bytes = Buffer.alloc(16 + count * stride);
  bytes.write('LPR2');
  bytes.writeUInt32BE(count, 4);
  bytes[12] = world;
  bytes[13] = Number(still);
  legacy.copy(bytes, 16, 12);
  return sign(bytes);
}

for (let n = 1; n <= 8; n++) {
  const images = eight.slice(0, n);
  for (let world = 0; world <= 3; world++) {
    for (const still of [false, true]) {
      const expected = fixture(n, world, still);
      // Include a nonzero byteOffset so subarray/Buffer views work correctly.
      const view = Buffer.concat([Buffer.alloc(3), expected]).subarray(3);
      assert.deepEqual(readPack(view), { images, world, still });
      assert.deepEqual(unpack(view), images);
      const bytes = Buffer.from(pack(images, world, still));
      if (world === 0 && !still) {
        assert.equal(bytes.toString('ascii', 0, 4), 'LPR1');
        assert.equal(bytes.length, 12 + stride * n);
        assert.deepEqual(bytes.subarray(12), expected.subarray(16));
      } else {
        assert.deepEqual(bytes, expected);
      }
      assert.equal(bytes.readUInt32BE(8), crc32(bytes.subarray(12)));
    }
  }
}
for (const n of [0, 9]) assert.throws(() => readPack(fixture(n, 0, false)));
for (const world of [-1, 4, 1.5, '1', NaN, null]) assert.throws(() => pack(eight, world));
for (const still of [0, 1, 'false', null]) assert.throws(() => pack(eight, 1, still));
assert.throws(() => pack([], 1));
assert.throws(() => pack([...eight, eight[0]], 1));

const full = fixture(8, 3, true);
assert.equal(full.length, 196768);
for (const length of [0, 11, 12, 13, 14, 15, 16, 196764, 196767]) {
  assert.throws(() => unpack(full.subarray(0, length)));
}
assert.throws(() => unpack(Buffer.concat([full, Buffer.alloc(1)])));
for (const i of [3, 8, 12, 13, 34, full.length - 1]) {
  const damaged = Buffer.from(full);
  damaged[i] ^= 1;
  assert.throws(() => readPack(damaged));
}
// Even with a correct CRC, reject unknown flags, reserved bytes and malformed images.
for (const [i, value] of [[3, 49], [3, 51], [7, 2], [12, 4], [13, 2], [14, 1], [15, 1], [28, 63]]) {
  const bad = fixture(1, 1, false);
  bad[i] = value;
  assert.throws(() => readPack(sign(bad)));
}
const blank = fixture(1, 0, false);
blank.fill(0, 16 + 18);
assert.throws(() => readPack(sign(blank)));
console.log('World pack PASS (LPR1 compatibility, 64 scene combinations, bounds, prefixes and checksums)');
