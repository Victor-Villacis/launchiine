// Draw once on the development machine. Four small white masks are shared
// across themes, tinted at draw time and never installed on the SD separately.
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { alpha, gradient, line, outline, path, rect, repeat, svg, url } from './svg.mjs';

function render(name, w, h, body) {
  const image = execFileSync('rsvg-convert', [], { input: svg(w, h, body) });
  writeFileSync(new URL('../../data/images/shelf' + name + '.png', import.meta.url), image);
}
const shine = gradient('light', ['#fff', '#eee']);
render('Card', 276, 202,
  rect(1, 5, 274, 197, '#000', 24, alpha(.14)) +
  rect(1, 1, 274, 197, '#fff', 24));
render('Focus', 288, 214,
  outline(4, 4, 280, 206, 30, '#fff', 6));
render('Folder', 124, 100,
  shine +
  path('M5 83V17Q5 6 16 6H49L63 18H108Q119 18 119 29V83Z', '#ccc') +
  rect(12, 23, 100, 44, '#fff', 7) +
  rect(9, 28, 106, 38, '#eee', 7) +
  path('M1 44Q0 34 11 34H113Q124 34 123 44L118 84Q117 94 105 94H19Q7 94 6 84Z', url('light')));
render('Cartridge', 124, 100,
  shine + rect(13, 2, 98, 96, '#ccc', 10) +
  rect(13, 2, 98, 86, url('light'), 10) +
  rect(22, 14, 80, 57, '#ddd', 5) +
  repeat(3, i => line('M43 ' + (76 + 4 * i) + 'H81', '#aaa', 2)));
