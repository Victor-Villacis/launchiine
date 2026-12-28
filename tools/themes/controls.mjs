import { alpha, circle, gradient, group, line, outline, path, rect, repeat, stroke, url } from './svg.mjs';

// Coordinates match Launchiine's texture slots, including padding. Keep the
// center of the selection overlay transparent for icons and folder labels.
function start(arcade) {
  const bars = {
    S: 'M20 0H0V11H20V22H0',
    T: 'M0 0H20M10 0V22',
    A: 'M0 22V6L6 0H14L20 6V22M0 13H20',
    R: 'M0 22V0H16L20 4V9L16 13H0M12 13L20 22',
  };
  const ink = arcade ? '#23112f' : '#ccf9ff';
  const glyphs = [...'START'].map((key, i) =>
    group(path(bars[key], 'none', stroke(ink, 5) + ' stroke-linecap="square" stroke-linejoin="round"'), `translate(${30 * i} 0)`)).join('');
  const band = arcade
    ? path('M81 267H311L299 315H69Z', '#140d2c') + path('M84 263H312L300 310H72Z', '#ffdb59') +
      path('M82 263H101L89 310H70ZM283 263H298L286 310H271Z', '#ff4f88') +
      path('M303 263H312L300 310H291Z', '#29e4d4')
    : rect(85, 262, 214, 52, '#05152a', 25, stroke('#65e7ff', 3)) + path('M105 277L119 288L105 299Z', '#61f6ff');
  return band + group(glyphs, arcade ? 'translate(123 276) skewX(-8)' : 'translate(129 277)');
}

export function controls(id) {
  const arcade = id === 'retro90s';
  const art = {};
  const add = (name, w, h, body) => { art[name] = { w, h, body }; };
  const accent = arcade ? '#ffdb59' : '#56e7ff';
  const rim = arcade ? '#a16ec6' : '#3e7999';
  const panel = arcade ? '#231536' : '#0a1c36';
  const row = arcade ? '#382157' : '#102d4d';
  const ink = arcade ? '#fff3da' : '#f1fcff';
  const berry = '#ff4785', mint = '#41edcf';
  const radius = arcade ? 8 : 32;
  const stripe = (x, y) => repeat(3, i => path(`M${x + 16 * i} ${y}h11l-6 12h-11z`, [berry, mint, accent][i]));
  const corners = (w, h, pad, arm, weight) => repeat(4, i =>
    group(line(`M${pad} ${arm}V${pad}H${arm}`, accent, weight), `translate(${i % 2 ? w : 0} ${i > 1 ? h : 0}) scale(${i % 2 ? -1 : 1} ${i > 1 ? -1 : 1})`));
  for (const selected of [true, false]) {
    const edge = selected ? accent : rim;
    let box;
    if (arcade) {
      box = rect(45, 50, 303, 303, selected ? berry : '#512356', 39) +
        rect(35, 35, 306, 306, selected ? mint : '#218296', 39) +
        rect(40, 40, 304, 304, '#150d2d', 38, stroke('#150d2d', 3)) +
        outline(46, 46, 292, 292, 35, edge, selected ? 14 : 5);
    } else {
      const gid = selected ? 'aqua' : 'glass';
      box = gradient(gid, selected ? ['#d9fffc', '#41fff2', '#38a7ff'] : ['#477699', '#15294e', '#193e64'], 'slant');
      if (selected) box += repeat(7, i => outline(42, 42, 300, 300, 54, '#41d8ff', 12 + i * 7).replace('<rect', '<rect opacity=".075"'));
      box += rect(42, 46, 300, 300, '#010b25', 53, alpha(0.68)) +
        rect(42, 42, 300, 300, url(gid), 53, stroke(edge, 4)) +
        outline(53, 53, 278, 278, 42, selected ? '#0b4884' : '#122744', 5);
    }
    add(selected ? 'tileSelected' : 'tile', 384, 384, box);
  }
  const highlight = arcade ? corners(384, 384, 19, 66, 13) :
    repeat(4, i => group(line('M15 80V58Q15 15 58 15H80', '#9ffff9', 8), `rotate(${i * 90} 192 192)`));
  add('tileSelectedOverlay', 384, 384, highlight + start(arcade));
  const blank = rect(0, 0, 128, 128, panel, 22);
  add('iconEmpty', 128, 128, blank + line('M54 64H74M64 54V74', rim, 3, 0.65));
  add('noGameIcon', 128, 128, blank + outline(32, 40, 64, 48, 8, rim, 4) +
    line('M43 64H59M51 56V72', ink, 4) + circle(76, 68, 3.5, accent) + circle(84, 60, 3.5, accent));

  // Segmented name bubble. The 12 px middle strip stretches horizontally.
  const body = rect(-6, 19, 24, 94, panel, 0, stroke(accent, 3));
  add('bubbleMid', 12, 132, body);
  for (const left of [true, false]) {
    const side = rect(19, 19, 132, 94, panel, arcade ? 16 : 47, stroke(accent, 3));
    add(left ? 'bubbleLeft' : 'bubbleRight', 66, 132, left ? side : group(side, 'translate(66 0) scale(-1 1)'));
  }
  for (const down of [true, false]) {
    const pointer = path('M2 2L21 27L40 2Z', panel) + line('M2 4L21 27L40 4', accent, 3);
    add(down ? 'bubblePointerDown' : 'bubblePointerUp', 42, 30, down ? pointer : group(pointer, 'translate(0 30) scale(1 -1)'));
  }
  add('dialogTop', 960, 96, rect(2, 2, 956, 144, panel, radius, stroke(rim, 4)) +
    line('M38 94H922', rim, 2) + (arcade ? stripe(42, 40) + stripe(878, 40) : rect(393, 90, 174, 6, accent, 3)));
  add('dialogMid', 960, 12, rect(2, -6, 956, 24, panel, 0, stroke(rim, 4)));
  add('dialogBottom', 960, 60, rect(2, -68, 956, 126, panel, radius, stroke(rim, 4)));
  add('dialogRow', 840, 93, rect(2, 2, 836, 89, row, radius, stroke(rim, 2)));
  add('dialogBack', 840, 84, rect(2, 2, 836, 80, arcade ? '#592443' : '#0f345b', radius, stroke(arcade ? berry : rim, 3)));
  add('dialogSelect', 876, 129, arcade ? corners(876, 129, 9, 48, 7) : outline(11, 11, 854, 107, 40, accent, 6));
  add('folderBar', 930, 108, rect(3, 3, 924, 102, panel, radius, stroke(rim, 3)) +
    (arcade ? stripe(26, 48) : rect(23, 30, 6, 48, accent, 3)));
  add('folderBack', 195, 159, rect(-26, -19, 211, 166, panel, radius, stroke(rim, 3)) +
    line('M143 64H57M83 37L54 64L83 91', ink, 10));
  add('folderWrench', 108, 108, rect(3, 3, 102, 102, row, radius, stroke(rim, 3)) +
    path('M70 21A22 22 0 0 0 43 48L19 72A10 10 0 0 0 34 87L58 63A22 22 0 0 0 85 36L72 49 57 34Z', ink));
  for (const left of [true, false]) {
    const arrow = (arcade
      ? path('M14 156L83 88H121L56 156L121 224H83Z', accent) + path('M86 156L118 124V188Z', mint)
      : circle(74, 157, 53, panel, stroke(rim, 3)) + line('M83 131L57 157L83 183', accent, 10));
    add(left ? 'leftArrow' : 'rightArrow', 156, 315, left ? arrow : group(arrow, 'translate(156 0) scale(-1 1)'));
  }
  add('pageDot', 21, 21, rect(5, 5, 11, 11, '#d5e4fa', arcade ? 1 : 5.5, alpha(0.67)));
  add('pageDotActive', 45, 33, rect(3, 7, 39, 19, accent, arcade ? 2 : 10));
  add('userFrame', 174, 174, rect(9, 9, 156, 156, panel, radius, stroke(rim, 4)) +
    (arcade ? stripe(98, 147) : rect(68, 155, 38, 4, accent, 2)));
  const swap = outline(28, 36, 54, 34, 4, ink, 5) + rect(34, 84, 47, 19, ink, 6) +
    line('M99 45V101M89 56L99 44L109 56M89 90L99 102L109 90', accent, 5);
  add('swapButton', 138, 138, rect(9, 9, 120, 120, panel, arcade ? 18 : 60, stroke(rim, 4)) + swap);
  add('swapTvCorner', 210, 174, rect(21, 22, 222, 184, panel, radius, stroke(rim, 4)) +
    group(swap, 'translate(34 20)'));
  add('buttonBadge', 54, 54, circle(27, 27, 24, row, stroke(rim, 3)));
  add('updateBadge', 36, 36, circle(18, 18, 16.5, arcade ? '#ff9465' : '#ffe18a', stroke(panel, 3)) +
    line('M18 25V10M12 16L18 10L24 16', panel, 3));
  return art;
}
