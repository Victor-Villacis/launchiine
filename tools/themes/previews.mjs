// Original sample library. No game files, personal profiles or online cover
// services are needed to open the picker. Shared shapes match the UI textures.
import { alpha, at, circle, gradient, group, line, outline, path, rect, repeat, rng, stroke, url } from './svg.mjs';
import { backdrop } from './scenes.mjs';
import { controls } from './controls.mjs';

const type = (x, y, text, size, fill = '#fff', extra = '') =>
  `<text x="${x}" y="${y}" font-family="sans-serif" font-weight="bold" font-size="${size}" fill="${fill}" ${extra}>${text}</text>`;

const palette = [
  ['#0089aa', '#06445b'], ['#f47857', '#a31554'], ['#27c6ee', '#045db3'], ['#783ec3', '#2c1653'], ['#e1b851', '#b14b38'],
  ['#3eb276', '#156366'], ['#ffb643', '#ca2440'], ['#fc9783', '#9b377b'], ['#6c90ee', '#423485'], ['#21acc6', '#132d68'],
  ['#b6ea92', '#169481'], ['#ff626e', '#9f2349'], ['#428bda', '#140e51'], ['#ea7ac4', '#742565'], ['#32aed7', '#313396']
];

function rocket() {
  return path('M46 97L29 133L60 98Z', '#ff642c') + path('M45 101L54 92L51 109Z', '#fff879') +
    path('M41 86Q22 84 18 102L41 98L60 108L71 124Q82 102 68 94Z', '#ff5948') +
    path('M36 90Q47 41 105 17Q111 79 60 104Z', '#f6f4dd') +
    path('M105 17Q111 79 60 104L51 98Q99 65 105 17', '#8de6ef') +
    path('M105 17Q93 21 77 33L102 48Q106 28 105 17', '#fb4f3f') +
    circle(75, 59, 13, '#0d316d', stroke('#ed833a', 4)) + circle(78, 55, 4, '#caf9ff');
}

function badge(i) {
  const white = '#fff8dc', gold = '#ffdf59', ink = '#1c174b';
  switch (i) {
    case 0: return path('M14 94Q20 34 39 34L89 34Q111 40 115 94Q109 110 88 82H39Q23 110 14 94', white) +
      line('M28 59H52M40 47V71', ink, 8) + circle(84, 65, 6, '#fd5b66') + circle(96, 52, 6, '#19b98d');
    case 1: return path('M73 2L17 76H54L42 125L112 46H75L95 2Z', gold, stroke('#691d48', 5)) + line('M62 43L43 65H79', white, 4);
    case 2: return circle(101, 34, 16, gold) + path('M-5 105L42 32L65 72L83 52L133 105V144H-5Z', '#253e75') +
      path('M18 69L42 32L61 65L43 57L32 66L30 59ZM68 73L83 52L103 73L82 66Z', white) +
      path('M-6 104Q52 70 132 97V142H-4Z', '#51e9b7');
    case 3: return path('M14 50L38 25H92L116 50L65 106Z', '#5edbf4', stroke(white, 4)) +
      path('M16 50H116L65 105Z', '#3d75df') + path('M42 50L65 27L87 50L65 104Z', '#b4faf9') + path('M16 50L40 25L65 25L42 50Z', white);
    case 4: return circle(64, 64, 42, '#90402a', stroke(gold, 9)) +
      path('M64 11L77 51L114 64L77 77L64 117L51 77L14 64L51 51Z', white) + circle(64, 64, 10, '#ed5c32');
    case 5: return path('M0 100Q51 57 75 100V138H0ZM48 103Q95 44 137 83V133H53Z', '#b2e949') +
      circle(63, 55, 24, gold) + repeat(8, j => group(rect(56, 15, 14, 28, white, 7), `rotate(${j * 45} 64 56)`)) + circle(64, 56, 14, '#ef8033');
    case 6: {
      const flag = repeat(8, j => repeat(4, k =>
        rect(15 + 12 * j, 39 + k * 12, 12.5, 12.5, (j + k) % 2 ? '#21214a' : white)));
      return group(flag, 'rotate(-18 64 64)');
    }
    case 7: return circle(65, 70, 43, gold) + rect(0, 77, 128, 52, '#452471') +
      repeat(6, j => rect(26 + j * 5, 79 + j * 7, 77 - 10 * j, 4, '#ff916c')) +
      path('M0 48L17 69L32 59L57 83L0 96ZM128 67L99 80L75 98L128 90Z', ink);
    case 8: return circle(64, 64, 34, '#feab53') + circle(52, 52, 12, '#ffe481') +
      group('<ellipse cx="64" cy="64" rx="55" ry="13" fill="none" stroke="#fef3dc" stroke-width="7"/>', 'rotate(-25 64 64)') + circle(99, 22, 7, white);
    case 9: return path('M7 104Q36 110 54 54Q76 4 122 44Q81 35 90 66Q100 92 128 88V128H0Z', '#2de4da') +
      path('M37 87Q67 2 122 44Q70 24 77 75L61 57Z', white);
    case 10: return rect(26, 23, 78, 83, '#23466c', 13) + rect(35, 30, 60, 48, '#a2feea', 8) +
      rect(43, 48, 9, 15, ink) + rect(78, 48, 9, 15, ink) + line('M56 65H74', ink, 4) + circle(84, 91, 6, gold) + circle(67, 91, 6, '#fb6c79');
    case 11: return path('M64 107L22 65C-2 35 40 8 64 39C88 8 130 35 106 65Z', '#ffe4cf') +
      path('M30 56Q26 38 43 38', 'none', stroke('#fff', 8));
    case 12: return at(rocket(), 5, -7, 0.94) + circle(30, 38, 5, gold);
    case 13: return line('M53 79V33L95 23V72', white, 10) + circle(38, 85, 18, white) + circle(80, 76, 18, white);
    default: return path('M11 85H119L97 105H36Z', '#ff694d') + path('M62 12V78H19ZM71 32V78H108Z', white) +
      line('M0 110Q30 115 64 110T129 110', '#6df6ff', 6);
  }
}

function gameIcon(i) {
  const fill = 'icon' + i;
  return gradient(fill, palette[i], 'slant') +
    `<defs><clipPath id="cut${i}">${rect(0, 0, 128, 128, 'white', 22)}</clipPath></defs>` +
    `<g clip-path="url(#cut${i})">` + rect(0, 0, 128, 128, url(fill)) + badge(i) +
    path('M-5 0H130V13L-5 66Z', '#fff', alpha(0.09)) + '</g>';
}

function plain(dark) {
  const random = rng(101);
  return rect(0, 0, 1280, 720, dark ? '#1a1b1e' : '#f6f9fc') +
    repeat(44, () => circle(random() * 1280, random() * 720, 14 + random() * 39,
      dark ? '#7a91b2' : '#a7c1dc', alpha(0.05 + random() * 0.19)));
}

export function gridPreview(id, showHints = true) {
  const illustrated = id === 'midnight' || id === 'retro90s';
  const arcade = id === 'retro90s', light = id === 'light';
  const art = controls(illustrated ? id : 'midnight');
  const draw = (name, x, y, scale = 2 / 3) => {
    const { w, h, body } = art[name];
    return at(body, x - w * scale / 2, y - h * scale / 2, scale);
  };
  let image = illustrated ? backdrop(id) : plain(!light);
  image += repeat(9, i => draw(i === 2 ? 'pageDotActive' : 'pageDot', 512 + i * 32, 26));
  image += repeat(15, i => {
    const x = 256 + i % 5 * 192, y = 138 + Math.floor(i / 5) * 192;
    const live = i === 12;
    const frame = illustrated ? draw(live ? 'tileSelected' : 'tile', x, y, 1.45 / 3) :
      rect(x - 72, y - 72, 144, 144, live ? '#11c8f4' : light ? '#fff' : '#292a2f', 25,
        stroke(live ? '#20bef4' : light ? '#bdc9db' : '#505154', 2));
    return frame + at(gameIcon(i), x - 64, y - 64) + (live ? draw('tileSelectedOverlay', x, y, 1.45 / 3) : '');
  });
  const accent = arcade ? '#ffdb59' : '#56e7ff';
  const ink = light ? '#3d4654' : '#fff8ee';
  const panel = arcade ? '#231536' : light ? '#ffffff' : illustrated ? '#0a1c36' : '#23252b';
  image += rect(523, 354, 234, 64, panel, arcade ? 10 : 32, stroke(illustrated ? accent : '#8293a8', 2)) +
    path('M627 417L640 433L653 417', panel) + line('M628 418L640 433L652 418', illustrated ? accent : '#8293a8', 2) +
    type(640, 397, 'Orbit Run', 33, ink, 'text-anchor="middle"');
  if (illustrated) {
    image += draw('leftArrow', 58, 360) + draw('rightArrow', 1222, 360) +
      draw('swapButton', 1228, 46) + draw('buttonBadge', 1260, 82) + type(1253, 89, 'X', 20);
    image += draw('userFrame', 74, 64) + circle(74, 43, 17, accent) + rect(45, 67, 58, 29, accent, 14);
  }
  if (!showHints) return image;
  const keys = [['A', 'Start'], ['Y', 'Organize'], ['+', 'Search'], ['ZL', 'Menu'], ['ZR', 'Quick'], ['X', 'Swap']];
  const rim = illustrated ? accent : '#8293a8';
  const cap = light ? '#edf2fa' : arcade ? '#351f57' : illustrated ? '#102a4b' : '#383c43';
  image += rect(184, 628, 912, 52, panel, arcade ? 10 : 26, stroke(rim, 2));
  for (const [i, [key, action]] of keys.entries()) {
    const width = key.length === 1 ? 34 : 43;
    const x = 640 + (i - 2.5) * 148 - (action.length * 11 + 8) / 2;
    image += rect(x - width / 2, 638, width, 32, cap, 16, stroke(illustrated ? (arcade ? '#ab71a9' : '#3b799d') : '#8599ad', 1.5)) +
      type(x, 661, key, key.length === 1 ? 19 : 16, illustrated ? accent : ink, 'text-anchor="middle"') +
      type(x + width / 2 + 7, 661, action, 19, ink);
  }
  return image;
}

// Documentation only. Use the same 1.5x skins and six-row layout as ListMenuFrame.
export function quickPreview(id, preferences) {
  const art = controls(id);
  const ink = id === 'retro90s' ? '#fff3da' : '#f5fbff';
  const label = (y, text, size) => type(640, y, text, size, ink, 'text-anchor="middle"');
  const rows = preferences
    ? ['Button hints   ·   Auto', 'Menu music   ·   On', 'Sound effects   ·   On', 'Grid animation   ·   On', 'Recent launches   ·   On', 'Clear recent launches']
    : ['Favorites   (8)', 'Recent launches   (12)', 'Add to favorites', 'Jump to page   ·   3 / 9', 'Console library', 'Menu preferences'];
  let image = gridPreview(id, false) + rect(0, 0, 1280, 720, '#282e34', 0, alpha(0.47));
  // Clip the top and bottom panel textures as the PNG renderer would.
  const panel = (name, y, height) => {
    const { w, h, body } = art[name];
    const mask = rect(0, 0, w, h, 'white');
    const svg = '<defs><clipPath id="' + name + '">' + mask + '</clipPath></defs>' +
      '<g clip-path="url(#' + name + ')">' + body + '</g>';
    return group(svg, 'translate(320 ' + y + ') scale(' + (2 / 3) + ' ' + (height / h) + ')');
  };
  image += panel('dialogMid', 88, 568) + panel('dialogTop', 25, 64) + panel('dialogBottom', 655, 40);
  image += label(67, preferences ? 'Menu preferences' : 'Quick menu', 30);
  image += label(124, preferences ? 'Applies to all users of this SD card' : 'Orbit Run', 22);
  rows.forEach((text, i) => {
    const y = 143 + 76 * i;
    image += at(art.dialogRow.body, 360, y, 2 / 3) + label(y + 41, text, 29);
  });
  image += at(art.dialogBack.body, 360, 615, 2 / 3) + label(653, 'Back', 29);
  return image + at(art.dialogSelect.body, 348, 131, 2 / 3);
}

function jacket() {
  const rand = rng(51);
  let cover = gradient('space', ['#140e46', '#254795', '#ff684e', '#ffd185']);
  cover += rect(0, 0, 430, 600, url('space'));
  cover += repeat(95, () => circle(430 * rand(), 385 * rand(), rand() * 1.9, '#cdffff', alpha(0.3 + rand() * 0.6)));
  cover += circle(136, 330, 105, '#ff8959') + circle(168, 309, 72, '#ffb469') + circle(344, 164, 29, '#6be2ed');
  cover += path('M0 489Q162 328 430 428V600H0Z', '#41215d') + path('M0 516Q284 401 430 501V600H0Z', '#1d1646');
  cover += path('M43 600L205 398L220 418L93 600Z', '#ff7449') + path('M66 600L209 402L175 493Z', '#ffeb68');
  cover += at(rocket(), 118, 178, 2.62);
  cover += group(type(43, 103, 'ORBIT', 91, '#cffdf5') + type(44, 178, 'RUN', 84, '#ffdc67'), 'skewX(-8)');
  return cover;
}

export function detailPreview(id) {
  const arcade = id === 'retro90s';
  let image = backdrop(id, true);
  image += at(jacket(), 95, 60);
  image += type(570, 155, 'Orbit Run', 48, arcade ? '#fff3da' : '#f5fbff');
  image += type(570, 209, 'USB   ·   1996   ·   Racing   ·   1–2 players', 26, arcade ? '#ffdb59' : '#56e7ff');
  const lines = [
    'Race your rocket through the canyon and',
    'catch the last shuttle home. Skim the dunes',
    'for a boost, then slingshot around the moon',
    'to set a new record.',
  ];
  lines.forEach((text, i) => {
    image += type(570, 278 + i * 37, text, 26, arcade ? '#ffe7cf' : '#e0f1ff', 'style="font-weight:normal"');
  });
  return image;
}
