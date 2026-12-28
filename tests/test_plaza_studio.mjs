// Offline Studio can build on a stock Node installation, without Blender or a browser.
import assert from 'node:assert/strict';
import { execFileSync, spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { pack, unpack } from '../extras/plaza/studio/pack.mjs';

const root = new URL('../extras/plaza/', import.meta.url);
const sets = JSON.parse(readFileSync(new URL('catalog.json', root)));
const cli = fileURLToPath(new URL('../tools/themes/build-plaza.mjs', import.meta.url));
const tmp = mkdtempSync(join(tmpdir(), 'plaza-studio-'));
try {
  const output = join(tmp, 'Plaza Studio.html');
  execFileSync(process.execPath, [cli, output]);
  const html = readFileSync(output, 'utf8');
  assert.match(html, /Content-Security-Policy/);
  assert.doesNotMatch(html, /<script[^>]* src=|<link|\/\* (?:STYLE|PACK|SETS|LOGIC) \*\//i);
  const data = JSON.parse(html.match(/^const sets = (.+);$/m)[1]);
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
    assert.deepEqual(Buffer.from(data[i].data, 'base64'), bytes);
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
  assert.throws(() => pack([]));
  assert.throws(() => pack(all.slice(0, 9)));
  assert.throws(() => pack([new Uint8Array(24594)]));
  const invisible = Buffer.from(all[0]);
  invisible.fill(0, 18);
  assert.throws(() => pack([invisible]));
  for (let n = 1; n <= 8; n++) {
    const mixed = Array.from({length:n}, (_, i) => all[(i * 11) % all.length]);
    assert.deepEqual(unpack(pack(mixed)).map(v => Buffer.from(v)), mixed);
  }
  assert.notEqual(spawnSync(process.execPath, [cli, output]).status, 0);
  assert.equal(readFileSync(output, 'utf8'), html);
  console.log('Plaza Studio PASS (48 residents, six packs, all roster sizes, invalid data and offline build)');
} finally {
  rmSync(tmp, {recursive:true, force:true});
}
