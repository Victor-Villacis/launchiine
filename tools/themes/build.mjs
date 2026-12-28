#!/usr/bin/env node
// Run `node tools/themes/build.mjs` with librsvg's rsvg-convert on PATH.
// Resources are checked in so a normal Wii U build has no art dependencies.
import { execFileSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { controls } from './controls.mjs';
import { backdrop } from './scenes.mjs';
import { gridPreview, detailPreview, quickPreview } from './previews.mjs';
import { svg } from './svg.mjs';

const images = new URL('../../data/images/', import.meta.url);
const gallery = new URL('../../docs/themes/', import.meta.url);
mkdirSync(gallery, { recursive: true });

function render(name, drawing, width, destination = images) {
  const args = width ? ['--width', width.toString()] : [];
  const png = execFileSync('rsvg-convert', args, { input: drawing, maxBuffer: 4 * 1024 ** 2 });
  writeFileSync(fileURLToPath(new URL(name + '.png', destination)), png);
}

for (const id of ['light', 'dark', 'midnight', 'retro90s']) {
  const grid = svg(1280, 720, gridPreview(id));
  render('thumb_' + id, grid, 144);
  render('preview_' + id, grid, 512);
  if (id === 'light' || id === 'dark') continue;

  render(id + '-quick', svg(1280, 720, quickPreview(id, id === 'retro90s')), 960, gallery);
  const details = svg(1280, 720, detailPreview(id));
  render('detail_' + id, details, 512);
  render(id, grid, 960, gallery);
  render(id + '-details', details, 960, gallery);
  render(id + '_background', svg(1280, 720, backdrop(id)), 960);
  render(id + '_infoBackground', svg(1280, 720, backdrop(id, true)), 640);
  for (const [name, shape] of Object.entries(controls(id))) {
    render(id + '_' + name, svg(shape.w, shape.h, shape.body));
  }
}
