// Compile a single offline HTML file. No server, external JS or live asset URLs.
import { readFileSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import { unpack } from '../../extras/plaza/studio/pack.mjs';

if (process.argv.length !== 3) throw Error('Usage: node tools/themes/build-plaza.mjs output.html');
const source = new URL('../../extras/plaza/', import.meta.url);
const read = path => readFileSync(new URL(path, source), 'utf8');
const catalog = JSON.parse(read('catalog.json')).map(({ id, title, characters }) => {
  if (!/^[a-z]+$/.test(id)) throw Error('Invalid group');
  const data = readFileSync(new URL('packs/' + id + '/residents.lpr', source));
  const names = characters.map(c => c.name);
  if (names.length !== 8 || names.length !== unpack(data).length) throw Error('Mismatch for ' + id);
  return { title, names, data: deflateSync(data, {level: 9}).toString('base64') };
});
const props = ['classic', 'market', 'sky', 'night', 'sails', 'sky-balloon-lift', 'airship-cozy', 'wish-sky-lantern'];
const scenery = Object.fromEntries(props.map(name => {
  const bytes = readFileSync(new URL('worlds/' + name + '.webp', source));
  if (bytes.toString('ascii', 8, 12) !== 'WEBP') throw Error('Bad scenery for ' + name);
  return [name, bytes.toString('base64')];
}));
const page = read('studio/template.html')
  .replace('/* STYLE */', () => read('studio/style.css'))
  .replace('/* PACK */', () => read('studio/pack.mjs'))
  .replace('/* SETS */', () => JSON.stringify(catalog).replaceAll('<', '\\u003c'))
  .replace('/* INVENTORY */', () => read('studio/inventory.mjs'))
  .replace('/* SCENERY */', () => JSON.stringify(scenery))
  .replace('/* WEATHER */', () => read('studio/weather.js'))
  .replace('/* LOGIC */', () => read('studio/studio.js'));
writeFileSync(process.argv[2], page, { flag: 'wx' });
