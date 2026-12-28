// Offline Studio can build on a stock Node installation, without Blender or a browser.
import assert from 'node:assert/strict';
import { execFileSync, spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { identify } from '../extras/plaza/studio/inventory.mjs';
import { crc32, deflateSync } from 'node:zlib';
import { decode64, expand, pack, unpack } from '../extras/plaza/studio/pack.mjs';

// Exercise the fallback even on hosts that ship Uint8Array.fromBase64.
function checkBase64() {
  for (const text of ['', 'AA==', 'AAE=', '+/8A', '3q2+7w==']) {
    assert.deepEqual(decode64(text), new Uint8Array(Buffer.from(text, 'base64')));
  }
  assert.throws(() => decode64('not*base64'));
}
checkBase64();
const native = Object.getOwnPropertyDescriptor(Uint8Array, 'fromBase64');
try {
  if (native) {
    Object.defineProperty(Uint8Array, 'fromBase64', { value: undefined });
    checkBase64();
  } else {
    const input = '/w==';
    const decoded = Uint8Array.of(255);
    Uint8Array.fromBase64 = text => {
      assert.equal(text, input);
      return decoded;
    };
    assert.equal(decode64(input), decoded);
  }
} finally {
  if (native) Object.defineProperty(Uint8Array, 'fromBase64', native);
  else delete Uint8Array.fromBase64;
}

const root = new URL('../extras/plaza/', import.meta.url);
const sets = JSON.parse(readFileSync(new URL('catalog.json', root)));
const cli = fileURLToPath(new URL('../tools/themes/build-plaza.mjs', import.meta.url));
const tmp = mkdtempSync(join(tmpdir(), 'plaza-studio-'));
try {
  const output = join(tmp, 'Plaza Studio.html');
  execFileSync(process.execPath, [cli, output]);
  const html = readFileSync(output, 'utf8');
  assert.match(html, /Content-Security-Policy/);
  assert.doesNotMatch(html, /<script[^>]* src=|<link|\/\* (?:STYLE|PACK|SETS|LOGIC|INVENTORY|WEATHER|SCENERY) \*\//i);
  const data = JSON.parse(html.match(/^const sets = (.+);$/m)[1]);
  const art = JSON.parse(html.match(/^const scenery = (.+);$/m)[1]);
  const expected = ['classic', 'market', 'sky', 'night', 'sails', 'sky-balloon-lift', 'airship-cozy', 'wish-sky-lantern'];
  assert.deepEqual(Object.keys(art).sort(), expected.sort());
  for (const name of expected) {
    const bytes = readFileSync(new URL('worlds/' + name + '.webp', root));
    assert.equal(bytes.readUInt32LE(4) + 8, bytes.length);
    assert.deepEqual(Buffer.from(art[name], 'base64'), bytes);
  }
  const js = html.split('<script type="module">')[1].split('</script>')[0];
  execFileSync(process.execPath, ['--input-type=module', '--check'], {input: js});
  assert.equal(data.length, 6);
  assert.equal(sets.length, data.length);
  const names = new Set();
  const all = [];
  for (const [i, group] of sets.entries()) {
    const bytes = readFileSync(new URL('packs/' + group.id + '/residents.lpr', root));
    assert.equal(data[i].title, group.title);
    assert.deepEqual(data[i].names, group.characters.map(c => c.name));
    assert.deepEqual(Buffer.from(await expand(decode64(data[i].data))), bytes);
    for (const c of group.characters) {
      assert.match(c.url, /^https:\/\/gobkit\.com\/freebies\/[a-zA-Z0-9]+\/[A-Za-z]+\.glb$/);
      assert.match(c.sha256, /^[0-9a-f]{64}$/);
      assert(Number.isFinite(c.yaw) && c.phase >= 0 && c.phase < 1);
      names.add(c.name);
    }
    const images = unpack(bytes);
    assert.equal(images.length, 8);
    assert.deepEqual(Buffer.from(pack(images)), bytes);
    const damaged = Buffer.from(bytes);
    damaged[500] ^= 4;
    assert.throws(() => unpack(damaged));
    assert.throws(() => unpack(bytes.subarray(1)));
    all.push(...images);
  }
  assert.equal(names.size, 48);
  assert(html.length < 1350000, 'Studio file exceeds offline budget');
  await assert.rejects(expand(deflateSync(new Uint8Array(196765))));
  await assert.rejects(expand(deflateSync(new Uint8Array(123))));
  await assert.rejects(expand(new Uint8Array(196765)));
  const people = all.map(data => ({data}));
  assert.deepEqual(identify([all[11], all[1]], people), [people[11], people[1]]);
  assert.throws(() => identify([all[1], all[1]], people));
  assert.throws(() => identify([all[1], new Uint8Array(24594)], people));
  assert.throws(() => pack([]));
  assert.throws(() => pack(all.slice(0, 9)));
  assert.throws(() => pack([new Uint8Array(24594)]));
  const invisible = Buffer.from(all[0]);
  invisible.fill(0, 18);
  assert.throws(() => pack([invisible]));
  for (let n = 1; n <= 8; n++) {
    const mixed = Array.from({length:n}, (_, i) => all[(i * 11) % all.length]);
    const encoded = pack(mixed);
    assert.equal(new DataView(encoded.buffer).getUint32(8), crc32(encoded.subarray(12)));
    assert.deepEqual(unpack(encoded).map(v => Buffer.from(v)), mixed);
  }
  assert.notEqual(spawnSync(process.execPath, [cli, output]).status, 0);
  assert.equal(readFileSync(output, 'utf8'), html);
  console.log('Plaza Studio PASS (48 residents, six packs, all roster sizes, invalid data and offline build)');
} finally {
  rmSync(tmp, {recursive:true, force:true});
}
