// Original artwork for the launcher. Run with Node and rsvg-convert.
// Each moving part is drawn from a small, immutable texture.
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { svg, path, line, circle, rect, stroke, gradient, url, alpha, repeat } from './svg.mjs';

const save = (name, w, h, shapes, size = w) => {
  const bytes = execFileSync('rsvg-convert', ['--width', String(size)], {input:svg(w,h,shapes)});
  writeFileSync(new URL('../../data/images/plaza_' + name + '.png',import.meta.url), bytes);
};
const ellipse = (x,y,rx,ry,fill,attrs='') =>
  `<ellipse cx="${x}" cy="${y}" rx="${rx}" ry="${ry}" fill="${fill}" ${attrs}/>`;
const white='#fff';
save('limb',26,20,gradient('shoe',['#fff','#cee9ff','#7faad0'])+rect(1,1,24,18,url('shoe'),9,stroke('#30578a',1.6)));
// A small jacket under the local account's existing profile texture.
save('outfit',60,46,gradient('jacket',['#7ffaff','#1ec2f3','#245ce1'])+
  rect(7,14,46,26,'#183e8b',11)+rect(2,8,56,23,url('jacket'),11,stroke('#153d89',2))+
  rect(9,3,42,34,url('jacket'),12,stroke('#153d89',2))+line('M30 9V33',white,2,.65)+
  path('M13 12L26 20L30 11L34 20L47 12L44 5H16Z',white));
save('shadow',96,22,gradient('shade',[['#071933',.5],['#071933',.26],['#071933',0]],'radial')+ellipse(48,11,48,11,url('shade')));
const heart=path('M48 54C40 47 25 39 25 26C25 12 42 9 48 21C55 9 71 12 71 26C71 39 56 47 48 54','#ff537b');
const sparkle=path('M48 9L55 24L72 27L60 39L62 54L48 47L33 54L36 39L24 27L41 24Z','#ffba38',stroke('#fd873d',2));
const hello=repeat(3,i=>circle(30+18*i,33,5.5,['#1acfc1','#398dfa','#af77ff'][i]));
const notes=path('M42 18L66 12V41A9 7 0 1 1 61 35V23L47 27V46A9 7 0 1 1 42 40Z','#8b69ef');
const play=rect(23,18,50,32,'#168aca',14)+line('M36 27V41M29 34H43',white,4)+circle(55,37,3,'#8efbea')+circle(63,31,3,'#ffe27f');
for(const [i,icon] of [heart,sparkle,hello,notes,play].entries()){
  const bubble=path('M29 3H67Q91 3 91 31Q91 59 66 59H56L40 72L41 59H29Q5 59 5 31Q5 3 29 3',white,stroke('#7db9dc',2));
  save('bubble'+i,96,76,bubble+icon);
}

// Translucent ceramic frames for the actual game icons.
save('frame',180,180,gradient('frost',['#ffffff','#e1f1f9','#fefeff'])+
  rect(4,7,172,172,'#396684',41,alpha(.24))+rect(2,2,176,170,url('frost'),39,stroke('#ffffff',4))+
  rect(17,16,146,146,'#93aabf',24,alpha(.21))+rect(20,19,140,140,white,22,alpha(.82)));
save('caption',680,76,rect(2,2,676,72,'#143350',36,stroke('#acfbfc',2)+' opacity=".86"'));
