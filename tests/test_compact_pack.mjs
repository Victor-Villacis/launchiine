// Compare the web stream codec with Node's independent zlib interface.
// Identical images and settings matter. Deflate blocks can differ by runtime.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { crc32, deflateSync, inflateSync } from 'node:zlib';
import { compactPack, openPack, pack, packLimit, prepareCast, readPack, unpack } from '../extras/plaza/studio/pack.mjs';

const raw = readFileSync(new URL('../extras/plaza/packs/town/residents.lpr', import.meta.url));
const stride = 18 + 64 * 96 * 4;
const people = unpack(raw);
const full = Buffer.from(await compactPack(people, 3, true));
assert.equal(full.toString('ascii', 0, 4), 'LPR3');
assert(full.length < 96 * 1024);
assert.throws(() => readPack(full));
assert.equal(packLimit, 196768);

for (let n = 1; n <= 8; ++n) {
  const images = people.slice(0, n);
  const write = await prepareCast(images);
  const previous = Buffer.from(write());
  const records = Buffer.concat(images);
  for (let world = 0; world < 4; ++world) {
    for (const still of [false, true]) {
      const bytes = Buffer.from(write(world, still));
      const payload = bytes.subarray(16);
      assert.equal(bytes.toString('ascii', 0, 4), 'LPR3');
      assert.equal(bytes.readUInt32BE(4), n);
      assert.deepEqual([...bytes.subarray(12, 16)], [world, Number(still), 0, 0]);
      assert.equal(bytes.readUInt32BE(8), crc32(records, crc32(bytes.subarray(12, 16))));
      assert.deepEqual(payload, previous.subarray(16));
      assert.deepEqual(inflateSync(payload), records);
      const reference = Buffer.concat([bytes.subarray(0, 16), deflateSync(records, { level: 1 })]);
      const old = pack(images, world, still);
      for (const input of [old, bytes, reference]) {
        const view = Buffer.concat([Buffer.alloc(3), input]).subarray(3);
        const opened = await openPack(view);
        assert.deepEqual(pack(opened.images, opened.world, opened.still), old);
      }
    }
  }
  assert.deepEqual(Buffer.from(write()), previous);
  assert.throws(() => write(4, false));
  assert.throws(() => write(1, 2));
}
for (const i of [0, 3, 4, 7, 9, 12, 13, 14, 15, 17, full.length - 1]) {
  const damaged = Buffer.from(full);
  damaged[i] ^= 1;
  await assert.rejects(openPack(damaged));
}
for (const length of [0, 11, 12, 15, 16, 17, full.length - 1]) {
  await assert.rejects(openPack(full.subarray(0, length)));
}
for (const extra of [Buffer.from([0]), full.subarray(16)]) {
  await assert.rejects(openPack(Buffer.concat([full, extra])));
}
for (const size of [0, 1, stride * 8 - 1, stride * 8 + 1, 1024 * 1024]) {
  await assert.rejects(openPack(Buffer.concat([full.subarray(0, 16), deflateSync(Buffer.alloc(size))])));
}
const malformed = Buffer.from(raw.subarray(12));
malformed[2] = 0;
const header = Buffer.from(full.subarray(0, 16));
header.writeUInt32BE(crc32(malformed, crc32(header.subarray(12))), 8);
await assert.rejects(openPack(Buffer.concat([header, deflateSync(malformed)])), /sprite/);
await assert.rejects(openPack(Buffer.alloc(packLimit + 1)));

// A noisy but valid single image should use its original, smaller representation.
const noisy = Buffer.from(people[0]);
let seed = 0x74288327;
for (let i = 18; i < noisy.length; ++i) {
  seed ^= seed << 13;
  seed ^= seed >>> 17;
  seed ^= seed << 5;
  noisy[i] = seed & 255;
}
assert.deepEqual(await compactPack([noisy]), pack([noisy]));
assert.deepEqual(await compactPack([noisy], 2), pack([noisy], 2));
const native = globalThis.CompressionStream;
try {
  globalThis.CompressionStream = undefined;
  assert.deepEqual(await compactPack(people, 1), pack(people, 1));
  assert.deepEqual(Buffer.from(await compactPack(people)), raw);
} finally {
  globalThis.CompressionStream = native;
}
console.log('Compact pack PASS (64 settings, record identity, malformed streams, fallback and reuse)');
