import { alpha, at, circle, gradient, group, line, path, rect, repeat, rng, stroke, url } from './svg.mjs';

// Draw at the launcher's 1280 × 720 layout size. The TV shares the scenery
// but has a quieter right column for up to two title lines and a synopsis.
function stars(rand, count, height, pixel) {
  return repeat(count, i => {
    const x = Math.floor(rand() * 1280), y = Math.floor(rand() * height);
    const color = ['#97e9ff', '#fff8ea', '#9cbaf9', '#ffd4f4'][i % 4];
    const r = 0.45 + rand() ** 3 * 1.45;
    if (i % 17 === 0) {
      const shape = pixel ? 'M-1 -6H1V-1H6V1H1V6H-1V1H-6V-1H-1Z' : 'M0 -8L1 -1L6 0L1 1L0 8L-1 1L-6 0L-1 -1Z';
      return at(path(shape, color), x, y, 0.6 + rand() * 0.7);
    }
    return pixel ? rect(x, y, 2, 2, color, 0, alpha(rand() * 0.7 + 0.2)) : circle(x, y, r, color, alpha(rand() * 0.74 + 0.19));
  });
}

function aurora(rand) {
  let body = gradient('ribbon', [['#00ffd2', 0], ['#04e7f4', 0.15, 0.38], ['#24f3d2', 0.75, 0.93], ['#4affa6', 0.05]]);
  body += gradient('rain', [['#98ffff', 0], ['#6affff', 0.65]]);
  for (let layer = 0; layer < 2; layer++) {
    const edge = x => 208 + layer * 44 + 70 * Math.sin((x - 295 + layer * 140) / 196) + 29 * Math.sin(x / 104);
    let curve = '';
    for (let x = -80; x <= 1400; x += 4) curve += `${x},${edge(x)} `;
    body += path(`M${curve} L1400,-92 H-80 Z`, url('ribbon'), alpha(0.43 - layer * 0.2));
    body += line('M' + curve, '#4ffff4', 1.8, 0.26);
    body += repeat(350, i => {
      const x = i * 4 - 50, y = edge(x), h = 45 + rand() * 78 + 40 * Math.cos(x / 70);
      return path(`M${x} ${y}l${h * 0.21} -${h}h${rand() * 9 + 1}l-${h * 0.21} ${h}z`,
        url('rain'), alpha(rand() * 0.18));
    });
  }
  return body;
}

function evergreens(rand, base, height, fill) {
  return repeat(116, i => {
    const x = i * 11.5 - 15, t = Math.abs(x - 665) / 665;
    const y = base + Math.sin(x / 61) * 10 - t ** 2 * 54;
    const h = 9 + (0.1 + t ** 2) * height * (0.32 + rand() * 0.68);
    return at(path('M0 -100L-10 -67L-5 -70L-16 -44L-8 -48L-22 -17L-6 -20L-4 2H4L6 -20L21 -17L8 -48L16 -44L5 -70L10 -67Z', fill), x, y, h / 100);
  }) + path(`M0,720 V${base - 70} Q630,${base + 55} 1280,${base - 62} V720Z`, fill);
}

function midnight(info) {
  const rand = rng(7543);
  let scene = gradient('night', ['#070e2a', '#103760', '#236793', '#0c2548']) +
    gradient('moonGlow', [['#7aeaff', 0.37], ['#69baff', 0]], 'radial') +
    gradient('lake', ['#1996ad', '#125480', '#0a244b', '#060f27']) +
    rect(0, 0, 1280, 720, url('night')) + stars(rand, 212, 375, false) + aurora(rand);
  for (const [x, y] of [[330, 68], [1050, 75], [863, 238], [143, 315]]) {
    scene += path(`M${x} ${y}l88 -42 -85 44z`, '#bbfcff', alpha(0.65));
  }
  const moon = info ? 79 : 1152;
  scene += circle(moon, 145, 129, url('moonGlow'));
  scene += at(path('M22 -41A47 47 0 1 0 45 14A40 40 0 1 1 22 -41Z', '#dbffff'), moon, 145);
  scene += path('M0 348L101 279 221 347 301 301 444 385 637 328 740 355 873 271 984 308 1123 263 1280 339V542H0Z', '#19517e');
  scene += path('M0 283L78 372 177 307 246 359 310 338 395 405 510 429 591 381 688 431 810 372 915 408 1054 326 1131 362 1248 282 1280 323V558H0Z', '#103867');
  scene += path('M0 283L78 372 12 328 30 353 0 331ZM177 307L246 359 186 335 171 363 169 334 120 357ZM1054 326L1131 362 1056 339 1019 365ZM1248 282L1280 323 1253 304 1247 333 1240 306 1165 347Z', '#57b1cf');
  scene += path('M0 343L73 406 141 367 286 445 396 413 640 482 812 418 880 452 988 393 1072 429 1212 349 1280 393V573H0Z', '#0b284e');
  scene += evergreens(rand, 547, 158, '#071d3d');
  scene += rect(0, 543, 1280, 177, url('lake'));
  scene += repeat(330, () => {
    const x = rand() * 1280, y = 545 + rand() ** 1.8 * 170;
    return rect(x, y, rand() * 66 + 4, rand() * 2 + 0.6, '#71efff', 1, alpha(0.04 + rand() * 0.27));
  });
  scene += path('M0 468Q100 537 339 559L0 584ZM1280 467Q1168 529 883 556L1280 590Z', '#061a37');
  scene += path('M0 641L67 620 158 651 390 680 510 720H0ZM1280 617L1200 594 1060 623 858 694 761 720H1280Z', '#050f26');
  scene += evergreens(rand, 742, 216, '#040e21');
  return scene;
}

function skyline(rand) {
  let body = '';
  for (let layer = 0; layer < 2; ++layer) {
    for (let x = 0; x < 1280;) {
      const width = Math.floor(20 + rand() * 38), height = Math.floor(48 + rand() * 143) - 18 * layer;
      const y = 535 - height;
      const ink = layer ? '#181031' : '#482263';
      const edge = layer ? '#c06ceb' : '#f579bb';
      body += rect(x, y, width + 1, height, ink) + rect(x, y, 2, height, edge, 0, alpha(0.48));
      if (rand() > 0.48) {
        body += rect(x + 6, y - 11, width - 12, 12, ink);
        body += rect(x + width / 2, y - 35, 2, 29, ink) + rect(x + width / 2 - 1, y - 36, 4, 4, '#ffbe82');
      }
      for (let j = 8; j < width - 5; j += 8) {
        for (let k = y + 10; k < 521; k += 10) {
          if (rand() > 0.35) continue;
          body += rect(x + j, k, 4, 4, rand() > 0.45 ? '#43e7ff' : '#ffb858', 0, alpha(0.72));
        }
      }
      x += width;
    }
  }
  return body;
}

function palm(x, y, scale) {
  const ink = '#150c2a';
  let leaves = '';
  for (const rot of [-105, -67, -27, 6, 40, 79, 122]) {
    leaves += group(path('M0 0 Q35 -86 129 -50 L102 -46 L104 -40 L84 -44 L91 -38 L72 -41 L78 -34 L61 -36 L68 -28 L46 -30 L51 -22 L35 -23 L34 -16 Q24 -18 0 0Z', ink), `rotate(${rot})`);
  }
  return group(path('M-39 304Q14 145 0 0 Q-12 161 -69 304Z', ink) + leaves, `translate(${x} ${y}) scale(${scale} ${Math.abs(scale)})`);
}

function retro(info) {
  const rand = rng(953);
  let scene = gradient('dusk', ['#180d39', '#452472', '#ab367e', '#ff7b72', '#231335']) +
    gradient('solar', ['#ffed84', '#ff9d55', '#fc377e']) +
    gradient('sunGlow', [['#ff783b', 0.74], ['#ff713e', 0]], 'radial') +
    gradient('road', ['#812784', '#361149', '#1a1136']) +
    rect(0, 0, 1280, 720, url('dusk')) + stars(rand, 180, 315, true);
  const x = info ? 92 : 1146, y = 199;
  scene += circle(x, y, 220, url('sunGlow'));
  scene += `<defs><clipPath id="sun"><circle cx="${x}" cy="${y}" r="101"/></clipPath></defs>`;
  const slats = repeat(9, i => rect(x - 104, y - 28 + i * 16, 208, 2 + i, '#7e266a'));
  scene += `<g clip-path="url(#sun)">${rect(x - 105, y - 102, 210, 206, url('solar'))}${slats}</g>`;
  scene += path('M0 315L144 244 228 315 316 264 523 370 930 272 1037 343 1280 237V525H0Z', '#602369', stroke('#ff499d', 3));
  scene += skyline(rand);
  scene += rect(0, 527, 1280, 193, url('road'));
  scene += repeat(39, i => line(`M${640 + 16 * (i - 19)} 527L${640 + 143 * (i - 19)} 726`, '#b83fd6', 1.8, 0.8));
  for (const h of [530, 534, 540, 549, 563, 584, 617, 662, 719]) scene += line(`M0 ${h}h1280`, '#de4cdd', 2, 0.85);
  scene += line('M0 526h1280', '#ff92d0', 4) + line('M0 529h1280', '#ff3998', 2);
  scene += palm(76, 223, 1.3) + palm(185, 385, 0.83) + palm(1192, 364, -0.96);
  scene += path('M0 547L104 571 244 660 520 720H0ZM1280 554L1164 617 930 720H1280Z', '#150c2a');
  scene += path('M0 674H150L196 720H0ZM1280 674H1130L1084 720H1280Z', '#301647');
  const colors = ['#35e3dc', '#ff417d', '#ffdb59'];
  scene += repeat(3, i => path(`M0 ${679 + i * 12}H${144 - i * 12}l8 8H0ZM1280 ${679 + i * 12}H${1136 + i * 12}l-8 8h${152 - i * 12}Z`, colors[i]));
  return scene;
}

export function backdrop(id, info = false) {
  const arcade = id === 'retro90s';
  let scene = arcade ? retro(info) : midnight(info);
  const base = arcade ? '#160c2e' : '#050c23';
  // Keep top page dots and bottom notices readable without washing out the edges.
  scene += gradient('edges', [[base, 0.77], [base, 0, 0.14], [base, 0, 0.78], [base, 0.34, 0.92], [base, 0.09]]);
  scene += rect(0, 0, 1280, 720, url('edges'));
  if (!info) {
    scene += gradient('scrim', [[base, 0], [base, 0.38, 0.18], [base, 0.38, 0.82], [base, 0]], 'across');
    return scene + rect(0, 0, 1280, 720, url('scrim'));
  }
  const accent = arcade ? '#ffdb59' : '#56e7ff';
  scene += gradient('reading', [[base, 0.09], [base, 0.4, 0.32], [base, 0.93, 0.435], [base, 0.92, 0.94], [base, 0.84]], 'across');
  scene += rect(0, 0, 1280, 720, url('reading'));
  scene += rect(83, 48, 454, 624, base, arcade ? 4 : 18, alpha(0.62));
  if (arcade) {
    scene += rect(83, 48, 454, 624, 'none', 3, stroke('#48ded6', 3));
    scene += line('M90 679H544V56', '#ff4b99', 6);
    scene += repeat(3, i => path(`M${574 + 24 * i} 74h17l-7 13h-17z`, ['#ff477a', '#43ead7', accent][i]));
  } else {
    scene += rect(83, 48, 454, 624, 'none', 18, stroke('#5faec9', 2));
    scene += rect(570, 78, 68, 6, accent, 3) + circle(653, 81, 3, '#6f91c9');
  }
  return scene + line('M671 81H1160', arcade ? '#734370' : '#1c4663', 2);
}
