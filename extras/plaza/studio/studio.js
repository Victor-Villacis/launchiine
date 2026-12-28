const select = selector => document.querySelector(selector);
const stage = select('#stage');
const groups = [];
let roster = [];
const history = [];
let revision = 0;
let preparing = false;
let readyRoster, writeCast;

function icon(name) {
  const badge = document.createElement('span');
  badge.setAttribute('aria-hidden', 'true');
  badge.innerHTML = '<svg><use href="#' + name + '"/></svg>';
  return badge;
}

function sprite(bytes) {
  const canvas = document.createElement('canvas');
  canvas.width = 64;
  canvas.height = 96;
  canvas.setAttribute('aria-hidden', 'true');
  const pixels = new ImageData(64, 96);
  for (let i = 0; i < pixels.data.length; i += 4) {
    const p = 18 + i;
    pixels.data[i] = bytes[p + 2];
    pixels.data[i + 1] = bytes[p + 1];
    pixels.data[i + 2] = bytes[p];
    pixels.data[i + 3] = bytes[p + 3];
  }
  canvas.getContext('2d').putImageData(pixels, 0, 0);
  return canvas;
}

let timer;
function note(text) {
  clearTimeout(timer);
  select('#notice').textContent = text;
  if (text) timer = setTimeout(() => { select('#notice').textContent = ''; }, 4000);
}

function onStage(person) {
  const button = document.createElement('button');
  button.title = 'Remove ' + person.name;
  button.setAttribute('aria-label', button.title);
  const image = document.createElement('canvas');
  image.width = 64;
  image.height = 96;
  image.getContext('2d').drawImage(person.card.firstChild, 0, 0);
  button.append(image, icon('close'));
  button.onclick = () => {
    const index = roster.indexOf(person);
    toggle(person);
    (stage.children[Math.min(index, roster.length - 1)] || select('#back')).focus({preventScroll:true});
  };
  return button;
}

// Keep stable controls, canvas pixels and focus for unchanged residents.
// Each card gets at most one preview canvas, first allocated on selection.
const vacancies = Array.from({length:8}, () => {
  const empty = document.createElement('div');
  empty.className = 'vacant';
  return empty;
});
function paintRoster() {
  for (let i = 0; i < 8; ++i) {
    const who = roster[i];
    const child = who ? (who.button ??= onStage(who)) : vacancies[i];
    if (!stage.children[i]) stage.append(child);
    else if (stage.children[i] !== child) stage.children[i].replaceWith(child);
  }
  let title = 'Your mix';
  for (const { set, members, load } of groups) {
    const match = roster.length === members.length && members.every((p, i) => roster[i] === p);
    if (!load.textContent || load.disabled !== match) {
      load.disabled = match;
      load.textContent = match ? 'Current set' : 'Use all 8';
      load.setAttribute('aria-label', load.textContent + ' · ' + set.title);
    }
    if (match) title = set.title;
    for (const p of members) {
      const selected = roster.includes(p);
      if (p.card.getAttribute('aria-pressed') === String(selected)) continue;
      p.card.setAttribute('aria-pressed', String(selected));
      p.card.querySelector('use').setAttribute('href', selected ? '#check' : '#plus');
    }
  }
  if (select('#label').textContent !== title) select('#label').textContent = title;
  select('#count').textContent = roster.length + ' / 8';
  select('#back').disabled = !history.length;
  select('#clear').disabled = !roster.length;
  select('#compatible').disabled = !roster.length;
  prepareDownload();
}

function remember() {
  if (history.length >= 50) history.shift();
  history.push({roster, ...preview.get()});
  revision++;
  select('#back').disabled = false;
}

function update(next) {
  if (next.length > 8) return note('Your plaza is full. Remove someone to make room.');
  remember();
  roster = next;
  note('');
  paintRoster();
}

function toggle(person) {
  update(roster.includes(person) ? roster.filter(p => p !== person) : [...roster, person]);
}

// Verify the entire library before the first interactive frame. No background
// fetches, and the browser cannot inflate an unbounded number of bytes.
const trays = await Promise.all(sets.map(async set => {
  const images = unpack(await expand(decode64(set.data)));
  if (images.length !== 8 || images.length !== set.names.length) throw Error('Invalid lineup');
  return { set, images };
}));
if (!trays.length) throw Error('Missing characters');
let category;
function filter() {
  const query = select('#search').value.trim().toLowerCase();
  for (const group of groups) {
    const { set, members, section, load } = group;
    for (const p of members) p.card.hidden = !(p.name + ' ' + set.title).toLowerCase().includes(query);
    section.hidden = (category && category !== group) || members.every(p => p.card.hidden);
    load.hidden = members.some(p => p.card.hidden);
  }
  select('#empty').hidden = groups.some(g => !g.section.hidden);
}

function tab(title, group) {
  const button = document.createElement('button');
  button.textContent = title;
  button.setAttribute('aria-pressed', String(!group));
  button.onclick = () => {
    select('#filters [aria-pressed=true]').setAttribute('aria-pressed', 'false');
    button.setAttribute('aria-pressed', 'true');
    category = group;
    select('#search').value = '';
    filter();
  };
  select('#filters').append(button);
}

tab('All sets');
for (const { set, images } of trays) {
  const section = document.createElement('section');
  section.innerHTML = '<div class="bar"><h3></h3><button></button></div><div class="grid"></div>';
  section.querySelector('h3').textContent = set.title;
  const load = section.querySelector('button');
  const members = set.names.map((name, i) => {
    const card = document.createElement('button');
    card.className = 'card';
    const person = { name, data: images[i], card };
    card.append(sprite(person.data), name, icon('plus'));
    card.onclick = () => toggle(person);
    section.querySelector('.grid').append(card);
    return person;
  });
  load.onclick = () => {
    update(members);
    note(set.title + ' selected. Use Undo to go back.');
  };
  const group = { set, section, load, members };
  groups.push(group);
  tab(set.title, group);
  select('#collection').append(section);
}

const library = groups.flatMap(g => g.members);
select('#top').onclick = () => window.scrollTo(0, 0);
select('#clear').onclick = () => update([]);
select('#back').onclick = () => {
  revision++;
  const previous = history.pop();
  roster = previous.roster;
  preview.set(previous);
  note('');
  paintRoster();
};
select('#mix').onclick = () => {
  const pool = library.slice();
  update(Array.from({length: 8}, () => pool.splice(Math.floor(Math.random() * pool.length), 1)[0]));
};
// Only the latest selection can enable Save. Coalesce rapid changes to a
// single outstanding job and skip compression when only the scene changed.
async function prepareDownload() {
  const button = select('#download');
  if (roster === readyRoster) {
    button.disabled = !roster.length;
    return;
  }
  button.disabled = true;
  if (preparing) return;
  preparing = true;
  try {
    while (roster !== readyRoster) {
      const selected = roster;
      const images = selected.map(person => person.data);
      let writer;
      if (images.length) {
        try {
          writer = await prepareCast(images);
        } catch {
          writer = (world, still) => pack(images, world, still);
          if (selected === roster) note('Compression unavailable. Saving a compatible pack.');
        }
      }
      if (selected !== roster) continue;
      readyRoster = selected;
      writeCast = writer;
    }
  } finally {
    preparing = false;
    button.disabled = !roster.length || roster !== readyRoster;
  }
}

function download(data) {
  const link = document.createElement('a');
  link.download = 'residents.lpr';
  link.href = URL.createObjectURL(new Blob([data], {type: 'application/octet-stream'}));
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(link.href), 30000);
  const size = (data.length / 1024).toFixed(1);
  note('residents.lpr · ' + size + ' KiB · See How to use for the SD path.');
}

select('#download').onclick = () => {
  if (!roster.length || roster !== readyRoster) return;
  const {world, still} = preview.get();
  download(writeCast(world, still));
};
select('#compatible').onclick = () => {
  select('dialog').close();
  const {world, still} = preview.get();
  download(pack(roster.map(p => p.data), world, still));
};
select('#open').onclick = () => select('#file').click();
select('#file').onchange = async event => {
  const file = event.target.files[0];
  event.target.value = '';
  if (!file) return;
  const before = revision;
  try {
    if (file.size > packLimit) throw Error('Too large');
    const saved = await openPack(new Uint8Array(await file.arrayBuffer()));
    const next = identify(saved.images, library);
    if (before !== revision) return note('Your mix changed. Open the file again to replace it.');
    update(next);
    preview.set(saved);
    note('Studio pack opened. Use Undo to go back.');
  } catch {
    note('Choose a valid Studio pack with unique characters from this library. Your mix is unchanged.');
  }
};
select('#search').oninput = filter;

roster = ['Corgi', 'Street Mime', 'Night Witch', 'Dino Hood Kid', 'Crowned Princess', 'Fox']
  .map(name => library.find(p => p.name === name)).filter(Boolean);
const preview = setupWorlds(remember);
paintRoster();
select('#failure').hidden = true;
select('main').hidden = false;
select('#open').disabled = select('#tips').disabled = false;
