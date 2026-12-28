// Small SVG primitives used by the two built-in themes. Only PNGs ship on Wii U.
export const rect = (x, y, w, h, fill, r = 0, extra = '') =>
  `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="${fill}" ${extra}/>`;
export const circle = (x, y, r, fill, extra = '') =>
  `<circle cx="${x}" cy="${y}" r="${r}" fill="${fill}" ${extra}/>`;
export const path = (d, fill, extra = '') => `<path d="${d}" fill="${fill}" ${extra}/>`;
export const line = (d, color, width = 1, alpha = 1) =>
  path(d, 'none', `stroke="${color}" stroke-width="${width}" opacity="${alpha}" stroke-linecap="round" stroke-linejoin="round"`);
export const group = (body, transform, opacity = 1) =>
  `<g transform="${transform}" opacity="${opacity}">${body}</g>`;
export const at = (body, x, y, scale = 1) => group(body, `translate(${x} ${y}) scale(${scale})`);
export const url = id => `url(#${id})`;
export const stroke = (color, width) => `stroke="${color}" stroke-width="${width}"`;
export const alpha = a => `opacity="${a}"`;
export const repeat = (n, fn) => Array.from({ length: n }, (_, i) => fn(i)).join('');
export function rng(seed) {
  return () => ((seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296);
}
export function gradient(id, colors, direction = 'down') {
  const stops = colors.map((c, i) => {
    const [color, a = 1, offset = i / (colors.length - 1)] = Array.isArray(c) ? c : [c];
    return `<stop offset="${offset}" stop-color="${color}" stop-opacity="${a}"/>`;
  }).join('');
  const radial = direction === 'radial';
  const axis = direction === 'down' ? 'x2="0" y2="1"' : direction === 'slant' ? 'x2="1" y2="1"' : '';
  const tag = radial ? 'radialGradient' : 'linearGradient';
  return `<defs><${tag} id="${id}" ${axis}>${stops}</${tag}></defs>`;
}
export const outline = (x, y, w, h, r, color, weight) => rect(x, y, w, h, 'none', r, stroke(color, weight));
export const svg = (width, height, content) =>
  `<svg xmlns="http://www.w3.org/2000/svg" width="${width}" height="${height}" viewBox="0 0 ${width} ${height}">${content}</svg>`;
