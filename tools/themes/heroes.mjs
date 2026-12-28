// Original companions for the living plaza. Rebuild with Node and rsvg-convert.
import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';
import { svg, group, path as p, line as l, circle as c, rect, gradient, url, stroke } from './svg.mjs';

const ink='#241934', white='#fffdf1', cream='#fff0c8', aqua='#7dfff6', gold='#ffdc55';
const e=(x,y,rx,ry,color,opacity=1) =>
  `<ellipse cx="${x}" cy="${y}" rx="${rx}" ry="${ry}" fill="${color}" opacity="${opacity}"/>`;
const pair = s => s + group(s,'translate(64 0) scale(-1 1)');
const star = (x,y,s,color=gold) => group(p('M0 -10L3 -3L9 0L3 3L0 10L-3 3L-9 0L-3 -3Z',color),
  `translate(${x} ${y}) scale(${s})`);
const eye = (x,y,s=1) => group(e(0,0,3.25,5.3,ink)+e(.3,2.8,2,1.5,'#68528c')+c(-.6,-2,1.45,white),
  `translate(${x} ${y}) scale(${s})`);
const smile = (x,y) => group(l('M-3 0Q0 4 3 0',ink,1.7),`translate(${x} ${y})`);
const shade = url('shade'), coat=url('coat'), trim=url('trim'), visor=url('visor');
const shadow = e(32,87,24,6,'#18243d',.12)+e(32,87,16,4,'#18243d',.15);
const boots = pair(l('M24 69L23 83',ink,10)+e(22,84,8,5,shade)+l('M18 83L22 82',white,1.7,.5));
const scarf = color => p('M14 46Q28 51 50 44L48 54Q32 62 17 55Z',color)
  +l('M21 52Q34 55 42 51',white,2,.4);
function jacket(left=64,right=62) {
  return l(`M19 53L11 ${left}M44 53L53 ${right}`,coat,11)
    + c(11,left,6,shade)+c(53,right,6,shade)
    + p('M21 44L43 44L49 71Q34 79 15 71Z',coat)
    + p('M21 46L31 61L42 46Z',shade)+l('M18 68Q32 73 46 68',ink,4,.7)
    + rect(28,66,8,7,gold,2)+rect(30,68,4,3,ink,1);
}
const heroes = [
  // A canyon lynx carrying a wind ribbon and trail pouch.
  [['#ffdd69','#ff922b','#bd392d'],['#65fff8','#079baa','#104f80'],['#ab5a36','#4e2035'],
    () => p('M42 72Q61 75 60 49Q53 51 48 61L40 61Z',trim)+p('M53 55L61 45L60 57L56 60Z',cream)
      +boots+jacket()+p('M20 49L2 54L8 60L4 67Q20 63 24 51Z','#ea2d50')+scarf('#ef3351')
      +l('M40 55L18 69',shade,4)+rect(14,63,12,10,shade,3)+c(20,66,1.6,gold)
      +pair(p('M10 30Q6 14 13 3L30 21Z',trim)+p('M14 22L14 10L23 19Z',shade))
      +p('M11 32Q9 9 32 13Q54 11 54 31L59 34L53 37L55 42Q30 61 8 42L12 37L6 35Z',trim)
      +pair(p('M19 17L24 23L23 15Z',shade)+p('M11 35L20 39L12 39Z',shade))
      +p('M12 40Q18 43 29 35Q40 42 52 39Q33 59 12 40',cream)+eye(20,31)+eye(39,30)
      +e(29,38,3.3,2.1,ink)+smile(29,41)+c(49,39,3,gold)],
  // Lantern moth with luminous, two-part wings.
  [['#fff8b8','#ffce45','#dc6540'],['#ecb5ff','#ad5cee','#633ba3'],['#6a498b','#301848'],
    () => pair(p('M26 64Q1 84 5 60L10 55Q0 40 5 32Q23 32 26 64Z',trim,stroke('#8d44ad',2))
      +e(10,45,4,7,white,.9)+c(11,63,3,white))
      +boots+jacket(61,59)+e(32,69,10,10,trim)+star(32,68,.65,white)
      +pair(l('M25 23Q24 8 16 7',shade,3)+c(15,7,5,trim))
      +e(32,35,22,21,coat)+e(32,37,18,14,shade)
      +pair(e(23,37,7.5,9,visor)+l('M19 33L22 31',white,2,.85))
      +p('M29 44L35 44Q32 51 29 44Z','#ff99ac')+star(32,23,.63,white)
      +pair(c(17,49,2,gold)+c(14,53,1.4,white))],
  // Elderberry scribe with a living wand and a curled leaf hood.
  [['#abf774','#55ba41','#187357'],['#70dec2','#098b76','#185171'],['#8c5838','#40273c'],
    () => boots+p('M22 43L44 41L54 78L44 74L39 80L32 74L22 80L11 76Z',coat)
      +l('M32 53L31 75',gold,2)+l('M17 53Q9 60 16 65',trim,9)
      +l('M41 54Q45 64 54 57',trim,10)+l('M52 84L57 34',shade,4)+c(54,58,5,cream)
      +e(30,38,19,18,cream)+eye(21,40,.83)+eye(36,40,.88)+smile(28,46)
      +p('M6 32Q16 26 20 17Q28 0 46 4L37 12Q44 23 52 23L39 35L29 30L19 37Z',trim)
      +l('M15 29Q29 26 33 11',cream,2,.6)+c(16,26,5,'#fb536d')+c(14,24,1.4,white)
      +c(30,55,5,gold)+c(30,55,3,'#ff566f')+c(57,36,6,trim)+star(57,36,.77,cream)],
  // Kiln guardian with a crown of flame and fractured basalt armor.
  [['#fff983','#ff9527','#ff3945'],['#fb6670','#a52744','#562140'],['#654563','#251d36'],
    () => boots+e(32,61,18,17,shade)+star(32,64,.96,'#ff573c')+star(32,64,.57,gold)
      +pair(p('M3 54L11 46L20 54L18 68L10 73L2 68Z',coat)+l('M4 60L9 63L16 60',gold,2))
      +p('M15 35Q6 23 17 10Q19 20 24 16L29 2Q44 10 42 21L50 12Q62 31 46 39Z',trim)
      +p('M23 27L32 11L40 30Z',cream)
      +p('M8 28L21 22L32 29L45 22L56 29L52 46L43 54L21 54L11 45Z',shade)
      +pair(p('M14 34L28 38Q20 51 14 34Z',gold)+l('M11 29L21 32',trim,3))
      +l('M27 47Q31 51 37 46',white,2.5)],
  // Tide-pool diver in a frilled sea hood.
  [['#9dffef','#24dcbf','#0a7e9c'],['#7bd5ff','#1e86d3','#36488d'],['#693d94','#1e295f'],
    () => p('M41 72Q53 77 53 67L49 57L56 60L61 54Q68 84 42 79Z',trim)
      +boots+jacket(59,65)+scarf('#ffd247')+e(33,61,6,7,cream)+c(33,61,4,trim)
      +pair(p('M20 24L2 18L7 30L2 35L15 42Z',trim)+l('M7 25L14 32',cream,2))
      +p('M27 20Q19 9 30 3L33 11L43 7L39 21Z',coat)
      +e(32,34,22,21,coat)+e(33,38,18,14,'#ffe6cb')
      +eye(25,37)+eye(42,36)+smile(34,43)+pair(e(20,42,3,1.8,'#ff958d'))
      +c(32,22,5,cream)+c(31,20,2,white)+pair(c(18,25,1.8,aqua))],
  // Alpine owl with swept frost feathers.
  [['#ffffff','#d6f6ff','#78c3e5'],['#a5dfff','#4177d8','#433286'],['#4d518c','#24325d'],
    () => pair(e(23,84,7,4,'#e99323'))+e(32,63,17,20,trim)+pair(l('M23 65L26 68L29 65','#65a9d1',2.5))+l('M29 72L32 75L35 72','#65a9d1',2.5)
      +pair(p('M21 51Q2 49 5 75L12 70L14 76L25 64Z',coat))
      +p('M13 49Q27 59 50 45L43 55L48 72L38 69L35 58L18 56Z','#ff6884')
      +p('M10 31L3 9L22 17L35 5L33 14L57 9L53 35Q51 53 31 53Q10 52 10 31Z',trim,stroke('#5196cb',1.3))
      +pair(p('M9 17L25 22L21 31Z',coat)+e(22,34,10,11,white)+e(22,34,7.4,8,shade)
        +c(24,35,4,'#4798ec')+c(20,31,2.7,white))
      +p('M27 40L32 37L37 40L32 46Z','#f1982c')+star(32,24,.6,coat)],
  // Comet courier in a gold flight suit and bubble helmet.
  [['#fff7a2','#ffc832','#ed7229'],['#ff86bd','#ec467e','#9c2961'],['#63549e','#282055'],
    () => boots+rect(12,44,39,25,shade,8)+jacket(60,54)
      +l('M22 54L41 68',cream,4)+rect(28,55,13,11,shade,3)+l('M32 60L37 60',aqua,2)
      +l('M18 21L11 8',shade,3)+star(10,8,.66,'#ff724f')
      +pair(rect(5,28,12,17,coat,5))+e(32,32,23,24,trim)
      +e(34,34,19,16,visor)+e(35,36,15,12,shade)
      +pair(e(26,35,2.8,4.9,aqua))+smile(33,42)
      +l('M20 28Q24 21 33 21',white,3,.86)+star(45,20,.72,white)],
  // Twilight knight with a coral plume and prism shield.
  [['#b4ffff','#40c8f0','#1b54aa'],['#9b83f5','#5443bf','#292e7d'],['#392f6c','#150f36'],
    () => p('M24 39L4 77L34 74L58 80L43 42Z','#dd416c')+boots+jacket()
      +p('M26 20Q22 -5 51 5L59 15L46 10L51 19Q32 9 35 23Z','#fb4776')
      +l('M28 12Q35 3 47 8','#ffbc79',3)
      +p('M9 41Q5 15 32 13Q57 14 55 41L42 53L20 53Z',coat)
      +p('M11 32L30 37L52 31L49 44L28 50L13 44Z',shade)
      +pair(l('M21 38L22 42',aqua,3))+p('M27 15L35 15L31 43L26 39Z',trim)
      +star(30,25,.6,white)+p('M36 56L49 51L61 57L59 71L48 79L37 70Z',trim,stroke('#363685',1.5))
      +star(49,64,1,white)+star(49,64,.56,'#e34879')]
];

for (const [i,[a,b,d,draw]] of heroes.entries()) {
  const defs=gradient('trim',a,'slant')+gradient('coat',b,'slant')+gradient('shade',d,'slant')
    + gradient('visor',['#80fcff','#3781d7','#503480'],'slant');
  const png = execFileSync('rsvg-convert',[],{input:svg(64,96,defs+shadow+draw())});
  writeFileSync(new URL(`../../data/images/plaza_hero${i}.png`,import.meta.url),png);
}
