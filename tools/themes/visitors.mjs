// Original overhead crowd sprites. Rebuild with node tools/themes/visitors.mjs and librsvg.
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { svg, group, path, line, circle, rect, gradient, url, alpha } from './svg.mjs';

// Shirt, hair and skin palettes, visible cheek width, facing direction and pose.
const visitors = [
  ['#ff6050','#bc233b','#67483a','#281c21','#ffd09d','#c67951', 0, 1,'walk'],
  ['#62c3ff','#2051c7','#ffe396','#9f5822','#ffe3c0','#db976b',10,-1,'wave'],
  ['#ffd248','#dd7517','#594039','#1e171e','#df9566','#874932',15, 1,'fold'],
  ['#61e7aa','#13886e','#ea8754','#812d26','#ffe3c0','#db976b', 0,-1,'open'],
  ['#ff86b2','#c02770','#483443','#151423','#ad654b','#672f25',12, 1,'walk'],
  ['#c694ff','#6239c4','#ffecb5','#bb762f','#ffcc95','#c77846',15,-1,'fold'],
  ['#35d9e6','#1170a2','#f5f5ec','#73788a','#e9ae77','#995737', 9, 1,'wave'],
  ['#ff9132','#cf3f25','#8f5a39','#351e25','#ffd6b5','#cd8259', 0,-1,'walk']
];
const ellipse = (x,y,rx,ry,fill,a=1) =>
  `<ellipse cx="${x}" cy="${y}" rx="${rx}" ry="${ry}" fill="${fill}" opacity="${a}"/>`;
const hair = url('hair'), shirt = url('shirt'), skin = url('skin');
const ink = '#182238';
function haircut(i) {
  switch (i) {
    case 0: return path('M13 34Q8 23 15 12L11 9L23 9L21 3L34 7L42 3L41 8Q56 12 51 33L46 41L45 37Q34 45 19 39L17 42Z',hair);
    case 1: return path('M13 30C7 3 45 -1 52 22Q43 22 39 16L40 31L35 37Q23 45 13 30',hair)
      + circle(17,24,7,shirt) + path('M18 19Q-1 16 8 37Q11 43 4 47Q22 49 20 32L22 23Z',hair);
    case 2: return circle(24,24,16,hair) + [[15,30],[13,21],[18,14],[24,10],[33,9],[41,12],[47,18],[35,21],[27,29]]
      .map(([x,y]) => circle(x,y,8,hair)).join('');
    case 3: return path('M10 44Q13 39 12 25C11 0 53 -1 52 25Q51 37 55 44Q30 54 10 44',hair)
      + line('M16 37Q14 14 30 11','#fff',3,.18);
    case 4: return path('M12 31C6 10 42 -2 52 23Q39 17 36 31L28 40Q17 41 12 31',hair)
      + ellipse(20,16,11,5,shirt) + ellipse(18,10,11,9,hair);
    case 5: return path('M12 31L8 30L14 21L9 22Q19 1 40 7L39 3L54 18L49 17L53 24L40 18L42 24L35 21L28 37L16 39Z',hair);
    case 6: return path('M12 32Q6 14 22 9L19 6Q42 0 54 22L48 19Q47 24 42 22L39 32L34 35L32 40L17 38Z',hair)
      + line('M16 19Q20 9 35 9','#fff',3,.4);
    case 7: return ellipse(32,24,20,18,hair) + [13,51].map(x =>
      circle(x,24,6,shirt) + ellipse(x,34,9,11,hair)).join('');
  }
}
function sprite(i,[light,dark,top,base,tone,shade,cheek,flip,pose]) {
  const defs = gradient('hair',[top,base],'slant') + gradient('skin',[tone,shade],'slant')
    + gradient('shirt',[light,light,dark],'slant');
  let body = '';
  for (const side of [-1,1]) {
    const x = 32 + 6*side, y = pose === 'walk' ? 85 + 2*side : 86;
    body += line(`M${x} 64L${x+side} ${y-2}`, '#344056',9)
      + ellipse(x+side+cheek/5,y,6,4,ink);
  }
  const arm = d => line(d,dark,9) + line(d,light,6,.74);
  if (pose === 'wave') body += arm('M41 49Q54 51 58 28') + circle(58,26,5,skin);
  else if (pose !== 'fold') {
    const x = pose === 'open' ? 57 : 49;
    body += arm(`M40 48L${x} 59`) + circle(x,62,5,skin);
  }
  body += path('M26 39Q18 42 20 54L17 67Q32 73 47 67L44 49Q43 40 37 39Z',shirt)
    + path('M23 41Q30 51 41 42L38 38L26 37Z',dark)
    + rect(27,35,11,10,skin,5);
  if (pose === 'fold') body += arm('M21 48Q19 66 41 54') + circle(44,54,5,skin);
  else {
    const x = pose === 'open' ? 7 : pose === 'walk' ? 13 : 16;
    body += arm(`M23 48L${x} 61`) + circle(x,64,5,skin);
  }
  body += ellipse(32,44,13,4,ink,.14) + ellipse(33,26,18,18,skin);
  if (cheek) {
    body += circle(50,32,3,tone) + ellipse(46,29,1.85,3,ink)
      + line('M43 24L47 24',base,1.7) + line('M42 36Q44 38 47 35','#803a30',1.4);
  } else body += circle(14,30,4,skin) + circle(50,30,4,skin);
  body += haircut(i);
  if (cheek) body += circle(46-cheek,32,4.5,skin);
  return svg(64,96,defs + ellipse(32,88,20,5,ink,.13) + ellipse(32,88,14,3,ink,.1)
    + group(body, flip < 0 ? 'translate(64 0) scale(-1 1)' : 'translate(0 0)'));
}
for (const [i,visitor] of visitors.entries()) {
  const png = execFileSync('rsvg-convert',[],{input:sprite(i,visitor)});
  writeFileSync(new URL(`../../data/images/plaza_visitor${i}.png`,import.meta.url),png);
}
