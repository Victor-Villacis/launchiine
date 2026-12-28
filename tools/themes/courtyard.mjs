// Original plaza floors. Run with Node.js, rsvg-convert and ImageMagick 7. Both lighting
// variants use exactly the same stone geometry so changing themes is seamless.
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { alpha, gradient, path, rect, rng, svg, url } from './svg.mjs';

const W = 1280, H = 720;
const mix = ([x, y], [u, v], t) => [x + (u - x) * t, y + (v - y) * t];
const project = ([x, y]) => [W / 2 + 35 * x / (1 - y / 40), 78 + 10.5 * y / (1 - y / 40)];
const coord = ([x, y]) => x.toFixed(2) + ' ' + y.toFixed(2);

// Intersect a polygon with the half-plane nearer to p than to its neighbor.
// A jittered triangular lattice keeps the stones irregular but evenly spaced.
function trim(cell, [x, y], [u, v]) {
  const side = ([a, b]) => (a - (x + u) / 2) * (u - x) + (b - (y + v) / 2) * (v - y);
  const out = [];
  let a = cell.at(-1);
  for (const b of cell) {
    const da = side(a), db = side(b);
    if ((da <= 0) !== (db <= 0)) out.push(mix(a, b, da / (da - db)));
    if (db <= 0) out.push(b);
    a = b;
  }
  return out;
}

function paving() {
  const random = rng(782411);
  const jitter = () => (random() - .5) * .52;
  const seeds = Array.from({ length: 36 }, (_, j) =>
    Array.from({ length: 49 }, (_, i) => [i - 24 + .5 * (j % 2) + jitter(), (j - 3) * .88 + jitter()]));
  const stones = [];
  for (let j = 2; j < seeds.length - 2; ++j) {
    for (let i = 2; i < seeds[j].length - 2; ++i) {
      const p = seeds[j][i], [x, y] = p, [sx, sy] = project(p);
      if (sx < -110 || sx > W + 110 || sy > H + 100) continue;
      let cell = [[x - 2, y - 2], [x + 2, y - 2], [x + 2, y + 2], [x - 2, y + 2]];
      for (let v = j - 2; v <= j + 2; ++v) {
        for (let u = i - 2; u <= i + 2; ++u) {
          if (u !== i || v !== j) cell = trim(cell, p, seeds[v][u]);
        }
      }
      // Leave narrow joints, then round each corner before projecting it.
      const corners = cell.map(c => mix(c, p, .05));
      const curved = corners.map((c, n) => {
        const next = corners[(n + 1) % corners.length];
        return [coord(project(mix(c, next, .19))), coord(project(mix(c, next, .81)))];
      });
      let d = 'M' + curved.at(-1)[1];
      corners.forEach((c, n) => {
        d += 'Q' + coord(project(c)) + ' ' + curved[n][0] + 'L' + curved[n][1];
      });
      stones.push({ d: d + 'Z', shade: Math.floor(random() * 7) });
    }
  }
  return stones;
}

const stones = paving();
function render(evening) {
  const palette = evening
    ? ['#385c7e', '#3b607f', '#405f86', '#426589', '#3a5a7e', '#416486', '#3e6284']
    : ['#edf5eb', '#eff6ef', '#f1f5eb', '#f9f8ed', '#e7f2ed', '#f3f7ef', '#eaf3e9'];
  const fog = evening
    ? [['#20426d', 1, 0], ['#6098b6', 1, .12], ['#8eccc9', .65, .23], ['#529bb0', .19, .41], ['#102341', .52, 1]]
    : [['#b0e2ec', 1, 0], ['#c7edea', 1, .12], ['#d3f4ed', .71, .24], ['#dbf1e8', .18, .48], ['#97ceca', .23, 1]];
  const glow = evening ? '#d6e4ff' : '#fffce0';
  const edge = evening ? '#102141' : '#80b8b6';
  let scene = gradient('fog', fog)
    + gradient('sun', [[glow, evening ? .21 : .53], [glow, 0]], 'radial')
    + gradient('edges', [[edge, 0, 0], [edge, 0, .52], [edge, .22, 1]], 'radial')
    + rect(0, 0, W, H, evening ? '#305171' : '#d4e8e0');
  scene += stones.map(({ d, shade }) => path(d, palette[shade])).join('');
  scene += rect(0, 0, W, H, url('fog'))
    + rect(-150, -190, 1420, 1080, url('sun'))
    + rect(-270, -370, 1820, 1460, url('edges'), 0, alpha(.95));
  const raw = execFileSync('rsvg-convert', ['--width', '960', '--height', '540'], { input: svg(W, H, scene) });
  // Reduce tiny gradient differences without dithering. Keep a plain opaque
  // RGB file so console decoders need no palette expansion or alpha handling.
  const png = execFileSync('magick', ['png:-', '+dither', '-colors', '256', '-type', 'TrueColor',
    '-depth', '8', '-strip', '-define', 'png:compression-level=9', 'png24:-'], { input: raw });
  const name = evening ? 'evening' : 'courtyard';
  writeFileSync(new URL('../../data/images/plaza_' + name + '.png', import.meta.url), png);
}
render(false);
render(true);
