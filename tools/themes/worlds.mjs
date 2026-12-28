// Bake distant scenery into one small still per world. Only independent moving
// objects stay separate. Coordinates are in the 1200 by 300 preview rectangle.
import { readFileSync, writeFileSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { join } from 'node:path';
import { alpha, circle, gradient, group, line, path, rect, repeat, rng, svg, url } from './svg.mjs';

const [source, target] = process.argv.slice(2);
const random = rng(4681);
const oval = (x, y, w, h, color, opacity = 1) =>
  '<ellipse cx="' +
  x +
  '" cy="' +
  y +
  '" rx="' +
  w +
  '" ry="' +
  h +
  '" fill="' +
  color +
  '" opacity="' +
  opacity +
  '"/>';
const textures = new Map();
function item(name, x, base, width, opacity = 1, mirror = false) {
  if (!textures.has(name)) {
    const b = readFileSync(join(source, name + '.png'));
    textures.set(name, { data: b.toString('base64'), ratio: b.readUInt32BE(20) / b.readUInt32BE(16) });
  }
  const h = width * textures.get(name).ratio;
  return group(
    '<use xlink:href="#' + name + '"/>',
    'translate(' +
      (x + ((mirror ? 1 : -1) * width) / 2) +
      ' ' +
      (base - h) +
      ') scale(' +
      (mirror ? -width : width) +
      ' ' +
      h +
      ')',
    opacity,
  );
}

function sky(night, aerial, width = 1200) {
  const tones = night
    ? ['#221955', '#61459e', '#f98e92', '#ffcf94']
    : aerial
      ? ['#517bde', '#9bafff', '#fdd7cb', '#fff5d5']
      : ['#5ac4ff', '#a3e8ff', '#fff6c6'];
  let art = gradient('sky', tones) + rect(0, 0, width, 190, url('sky'));
  const sun = night ? 719 : 692;
  art +=
    gradient(
      'halo',
      [
        ['#fffaca', 0.8],
        ['#fff2ba', 0],
      ],
      'radial',
    ) +
    circle(sun, 60, 115, url('halo')) +
    circle(sun, 60, night ? 22 : 30, night ? '#fff8d4' : '#ffffdb');
  if (night)
    art += repeat(98, () => circle(random() * 1200, random() * 95, random() * 1.6 + 0.3, '#fff8cf', alpha(0.7)));
  else
    art += [
      [57, 77, 118],
      [319, 75, 97],
      [563, 93, 127],
      [753, 70, 58],
      [1029, 73, 107],
    ]
      .map(([x, y, w]) => item('sky-cloud-cushion', x, y, w, 0.69))
      .join('');
  // Three staggered ridgelines separate the foreground from the horizon.
  for (let i = 0; i < 3; i++) {
    const colors = night
      ? ['#865a93', '#584279', '#303662']
      : aerial
        ? ['#c3b0e7', '#dcd1ed', '#e9e3fd']
        : ['#83ced0', '#69c2ae', '#65be85'];
    art += path(
      'M-80 178V' + (109 + 13 * i) + repeat(12, () => 'q60 ' + (-22 - 55 * random()) + ' 120 0') + 'V190H-80Z',
      colors[i],
      alpha(0.55 + i * 0.17),
    );
  }
  return art;
}

function square(night) {
  const road = night ? ['#9684ab', '#615c8e', '#434273'] : ['#ffedbe', '#f8d4a2', '#f0c492'];
  let art =
    gradient('paving', road) +
    rect(0, 164, 1200, 142, url('paving')) +
    oval(600, 244, 515, 53, night ? '#827ba8' : '#fff1c6', 0.62);
  for (let i = 0, y = 165; i < 13; i++) {
    const w = 24 + i * 6,
      h = w * 0.31;
    art += repeat(Math.ceil(1200 / w) + 2, (j) =>
      rect(
        (j - 1 + (i % 2) * 0.5) * w,
        y,
        w - 1,
        h - 1,
        random() < 0.6 ? 'white' : '#8d6056',
        h * 0.27,
        alpha(0.035 + random() * 0.11),
      ),
    );
    y += h;
  }
  return art;
}

function trim(night) {
  const palette = ['#fd7562', '#ffcf40', '#ffffff', '#4de7de'];
  return repeat(2, (i) =>
    group(
      oval(15, 278, 157, 30, '#418767', 0.36) +
        item('bush', 35, 322, 151) +
        item('bush', 112, 331, 109) +
        repeat(18, (j) => circle(random() * 128, 253 + random() * 49, 1.4 + random() * 3, palette[j % 4])),
      i ? 'translate(1200) scale(-1 1)' : 'translate(0)',
      night ? 0.8 : 1,
    ),
  );
}

function fair() {
  let art = sky(false, false) + rect(0, 151, 1200, 26, '#a8dd76');
  for (let i = 0; i < 32; i++) art += item('oak-tree', i * 40, 166, 24 + random() * 35, 0.69);
  art +=
    item('clock-tower', 335, 148, 39) +
    item('flower-shop', 389, 163, 82) +
    item('bakery', 267, 163, 91) +
    item('bakery', 937, 167, 107) +
    item('flower-shop', 1012, 158, 115) +
    item('apple-tree', 469, 160, 69) +
    item('oak-tree', 738, 163, 65) +
    item('oak-tree', 200, 168, 116) +
    item('oak-tree', 903, 172, 68) +
    item('body', 830, 161, 78) +
    item('cherry-blossom-tree', 46, 192, 241) +
    item('apple-tree', 1123, 188, 194);
  for (let i = 0; i < 35; i++) art += item('bush', i * 36, 171, 25 + random() * 25, 0.9);
  art += square(false);
  for (const side of [97, 1103]) art += oval(side, 226, 130, 17, '#966532', 0.22);
  art += item('market-stall', 73, 232, 197) + item('market-cart', 1127, 234, 129);
  // Two strings of festival pennants leave the centre of the sky clear.
  art += repeat(2, (i) =>
    group(
      line('M0 0Q184 94 376 -4', '#485272', 1.7, 0.75) +
        repeat(16, (j) => {
          const t = (j + 0.5) / 16,
            a = t * 376,
            b = 187 * t * (1 - t) - 4 * t;
          return group(
            path('M-10 0H10L0 18Z', ['#ff6752', '#ffdf5a', '#f6fcff', '#26c0b0'][j % 4]),
            'translate(' + a + ' ' + b + ') rotate(' + (27 - 54 * t) + ')',
          );
        }),
      i ? 'translate(1200 -11) scale(-1 1)' : 'translate(0 -11)',
    ),
  );
  return art + trim(false);
}

function islands() {
  let art =
    sky(false, true) +
    item('sky-island-waterfall', 694, 147, 91, 0.76) +
    item('sky-lighthouse', 365, 157, 82) +
    item('sky-island-farm', 1043, 159, 164) +
    item('sky-island-cottage', 121, 168, 150);
  for (let i = 0; i < 10; i++) art += item('sky-cloud-cushion', i * 134, 201 + random() * 21, 209, 0.94);
  art += gradient('deck', ['#fff1d5', '#f1c094', '#d79878']) + rect(0, 175, 1200, 127, url('deck'));
  for (let i = 0; i < 26; i++) art += line('M' + i * 50 + ' 175l' + (i - 12) * 32 + ' 130', '#864331', 2, 0.2);
  for (const side of [0, 1])
    art += group(
      line('M-6 201Q72 235 135 188Q178 205 225 172', '#965339', 5) +
        repeat(
          3,
          (j) =>
            rect([26, 124, 219][j], [188, 175, 163][j], [22, 16, 12][j], [57, 36, 21][j], '#9c5741', 4) +
            oval([37, 132, 225][j], [188, 175, 163][j], [11, 8, 6][j], 4, '#ffd489'),
        ) +
        item('sky-cloud-cushion', 12, 321, 244),
      side ? 'translate(1200) scale(-1 1)' : 'translate(0)',
    );
  return art;
}

function lanterns() {
  let art =
    sky(true, false) +
    gradient('mist', [
      ['#332459', 0],
      ['#402169', 0, 0.45],
      ['#482761', 0.6],
    ]);
  for (let i = 0; i < 21; i++) art += item('tea-house-front', 64 * i, 177, 53 + random() * 21);
  art +=
    rect(0, 0, 1200, 171, url('mist')) +
    item('cherry-blossom-tree', 954, 170, 206) +
    item('tea-house-front', 252, 172, 146) +
    item('tea-house-front', 1033, 173, 139) +
    item('cherry-blossom-tree', 99, 174, 213) +
    square(true);
  art += gradient(
    'light',
    [
      ['#ffae46', 0.68],
      ['#ff7844', 0],
    ],
    'radial',
  );
  for (const x of [92, 1108]) art += oval(x, 218, 165, 74, url('light'));
  art += item('night-market-stall', 81, 229, 198) + item('noodle-stall', 1116, 231, 186);
  for (const x of [25, 192, 359, 841, 1008, 1175]) art += item('lantern-string-row', x, 153, 177);
  art += trim(true) + rect(0, 0, 1200, 300, '#272250', 0, alpha(0.22));
  for (const x of [25, 192, 359, 841, 1008, 1175])
    art += repeat(5, (i) => circle(x - 60 + i * 30, 32 + (2 - Math.abs(i - 2)) * 4, 32, url('light')));
  return art;
}

function render(width, height, layers, pixels) {
  const defs = [...textures]
    .map(
      ([id, { data }]) =>
        '<image id="' +
        id +
        '" width="1" height="1" preserveAspectRatio="none" xlink:href="data:image/png;base64,' +
        data +
        '"/>',
    )
    .join('');
  const doc = svg(width, height, '<defs>' + defs + '</defs>' + layers).replace(
    '<svg ',
    '<svg xmlns:xlink="http://www.w3.org/1999/xlink" ',
  );
  return execFileSync('rsvg-convert', ['--width', String(pixels)], { input: doc, maxBuffer: 5000000 });
}

for (const [name, scene] of Object.entries({ market: fair, sky: islands, night: lanterns })) {
  textures.clear();
  const layers = scene();
  const raw = render(1200, 300, layers, 1920);
  execFileSync('cwebp', ['-quiet', '-q', '87', '-m', '6', '-o', join(target, name + '.webp'), '--', '-'], {
    input: raw,
  });
}

// The Wii U needs clear ground under the five icons and all 30 walker paths.
// Draw an original perspective floor and place scenery above the walking area.
function tv(name) {
  const night = name === 'night',
    high = name === 'sky';
  let art = sky(night, high, 1280);
  if (name === 'market') {
    for (let i = 0; i < 35; i++) art += item('oak-tree', i * 38, 147, 28 + random() * 27);
    art +=
      item('bakery', 246, 151, 85) +
      item('flower-shop', 445, 137, 72) +
      item('clock-tower', 539, 151, 28) +
      item('bakery', 794, 147, 69) +
      item('oak-tree', 1047, 148, 79) +
      item('body', 1110, 153, 71) +
      item('cherry-blossom-tree', 65, 155, 190) +
      item('apple-tree', 1246, 161, 155);
    for (let i = 0; i < 38; i++) art += item('bush', i * 36, 159, 24 + random() * 24);
  } else if (high) {
    art +=
      item('sky-island-farm', 94, 152, 162) +
      item('sky-island-waterfall', 514, 140, 68) +
      item('sky-lighthouse', 222, 161, 75) +
      item('sky-island-cottage', 1212, 157, 132);
    for (let i = 0; i < 12; i++) art += item('sky-cloud-cushion', i * 113, 181 + random() * 10, 146);
  } else {
    for (let i = 0; i < 22; i++) art += item('tea-house-front', 61 * i, 160, 50 + random() * 19);
    art +=
      gradient('mist', [
        ['#332459', 0],
        ['#482761', 0.6],
      ]) +
      rect(0, 0, 1280, 160, url('mist')) +
      item('cherry-blossom-tree', 1155, 174, 215) +
      item('tea-house-front', 148, 163, 124) +
      item('cherry-blossom-tree', 30, 170, 161) +
      item('tea-house-front', 1227, 166, 134) +
      item('lantern-string-row', 76, 150, 166) +
      item('lantern-string-row', 1091, 146, 150);
  }
  const tile = night
    ? ['#8676a2', '#666285', '#3e4269']
    : high
      ? ['#ffedcb', '#fff0d9', '#e4b994']
      : ['#fed9a1', '#fff3da', '#e8c7a3'];
  art += gradient('ground', tile) + rect(0, 155, 1280, 565, url('ground'));
  for (let i = 0, y = 155; y < 720; i++) {
    const size = 27 + i * 3.2,
      h = size * 0.46;
    art += repeat(Math.ceil(1280 / size) + 2, (j) =>
      rect(
        (j - 1 + (i % 2) * 0.5) * size,
        y,
        size - 1,
        h - 1,
        random() < 0.66 ? 'white' : '#946152',
        h * 0.24,
        alpha(0.027 + random() * 0.072),
      ),
    );
    y += h;
  }
  if (!high) {
    art +=
      oval(81, 201, 112, 13, '#644837', 0.21) +
      oval(1233, 202, 96, 14, '#644837', 0.21) +
      item(night ? 'night-market-stall' : 'market-stall', 57, 209, 161) +
      item(night ? 'noodle-stall' : 'market-cart', 1225, 206, night ? 133 : 105);
    art += item('bush', 7, 754, 132) + item('bush', 1280, 744, 112);
    if (night) art += rect(0, 0, 1280, 720, '#291742', 0, alpha(0.16));
  } else {
    for (const x of [12, 1260]) art += item('sky-cloud-cushion', x, 739, 166);
  }
  return art;
}

function gameTexture(name, raw, args, format) {
  const png = execFileSync(
    'magick',
    ['png:-', ...args, '-depth', '8', '-strip', '-define', 'png:compression-level=9', format + ':-'],
    { input: raw },
  );
  writeFileSync(join(target, 'plaza_' + name + '.png'), png);
}
for (const name of ['market', 'sky', 'night']) {
  textures.clear();
  // Preserve the exact colors of the existing 256-color render. The PNG8
  // preset quantizes again. Color type 3 only indexes the existing palette.
  const palette = ['+dither', '-colors', '256', '-type', 'TrueColor', '-define', 'png:color-type=3'];
  gameTexture(name, render(1280, 720, tv(name), 768), palette, 'png');
}
for (const [name, size] of [
  ['sails', 104],
  ['airship-cozy', 126],
  ['wish-sky-lantern', 48],
]) {
  gameTexture(name.replaceAll('-', '_'), readFileSync(join(source, name + '.png')), ['-resize', size + 'x'], 'png32');
}
