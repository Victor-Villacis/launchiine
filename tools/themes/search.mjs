// Original controls drawn at their logical size. Only one theme is decoded,
// on first use, with no icon fonts or extra runtime vector renderer.
import {execFileSync} from 'node:child_process';
import {writeFileSync} from 'node:fs';
for (const [prefix, surface, tile, accent, line] of [
    ['', '#ffffff', '#e6f2fa', '#035581', '#7196ac'],
    ['dark_', '#191e27', '#283342', '#80dfff', '#55687d'],
    ['midnight_', '#081a31', '#102e4a', '#58eaff', '#3e7fa0'],
    ['retro90s_', '#211334', '#381d4f', '#ffe65a', '#b478cb'],
]) {
    function save(name, w, h, body) {
        const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" fill="none" stroke-width="3" stroke-linecap="round" stroke-linejoin="round">${body}</svg>`;
        const png = execFileSync('rsvg-convert', [], {input:svg});
        writeFileSync(new URL('../../data/images/'+prefix+name+'.png', import.meta.url), png);
    }
    const radius = prefix === 'retro90s_' ? 10 : 33;
    const bg = (x, w, fill, stroke) => `<rect x="${x+1}" y="1" width="${w-2}" height="66" rx="${radius}" fill="${fill}" stroke="${stroke}" stroke-width="2"/>`;
    const lens = (x, y, scale) => `<g transform="translate(${x} ${y}) scale(${scale})" stroke="${accent}"><circle r="10"/><path d="M7 7l9 9"/></g>`;
    save('searchStrip', 1048, 68,
      bg(0,612,surface,accent)+bg(626,216,tile,line)+bg(856,192,tile,line)+lens(32,31,1)+
      `<path stroke="${line}" stroke-width="1.5" d="M110 16v36M484 16v36"/>
       <g stroke="${accent}"><path d="M651 25h26m-26 9h26m-26 9h26"/>
       <g fill="${tile}"><circle cx="659" cy="25" r="3"/><circle cx="669" cy="34" r="3"/><circle cx="659" cy="43" r="3"/></g>
       <circle cx="892" cy="34" r="13"/><path d="M887 29l10 10m0-10l-10 10"/></g>`);
    save('searchEmpty', 588, 166,
      `<rect x="1" y="1" width="586" height="164" rx="${radius}" fill="${surface}" stroke="${line}" stroke-width="2"/>`+lens(77,75,2.05));
}
