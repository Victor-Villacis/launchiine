const select = selector => document.querySelector(selector);
const stage = select('#stage');
const groups = [];
let roster = [];
const history = [];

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
  timer = setTimeout(() => { select('#notice').textContent = ''; }, 4000);
}

function update(next) {
  if (next) {
    if (next.length > 8) return note('Your plaza is full. Remove someone to make room.');
    if (history.length >= 50) history.shift();
    history.push(roster);
    roster = next;
  }
  note('');
  stage.replaceChildren();
  for (const person of roster) {
    const button = document.createElement('button');
    button.title = 'Remove ' + person.name;
    button.setAttribute('aria-label', button.title);
    button.append(sprite(person.data), icon('close'));
    button.onclick = () => {
      const index = roster.indexOf(person);
      update(roster.filter(p => p !== person));
      (stage.children[Math.min(index, roster.length - 1)] || select('#back')).focus({ preventScroll: true });
    };
    stage.append(button);
  }
  for (let i = roster.length; i < 8; i++) {
    const empty = document.createElement('div');
    empty.className = 'vacant';
    stage.append(empty);
  }
  let title = 'Your mix';
  for (const { set, members, load } of groups) {
    const match = roster.length === members.length && members.every((p, i) => roster[i] === p);
    if (match) title = set.title;
    load.disabled = match;
    load.textContent = match ? 'Current set' : 'Use all 8';
    load.setAttribute('aria-label', load.textContent + ' · ' + set.title);
    for (const p of members) {
      const selected = roster.includes(p);
      p.card.setAttribute('aria-pressed', String(selected));
      p.card.lastChild.replaceWith(icon(selected ? 'check' : 'plus'));
    }
  }
  select('#label').textContent = title;
  select('#count').textContent = roster.length + ' / 8';
  select('#back').disabled = !history.length;
  select('#download').disabled = select('#clear').disabled = !roster.length;
}

// Keep the controls hidden until every group and record has been checked.
const trays = sets.map(set => {
  const images = unpack(Uint8Array.from(atob(set.data), c => c.charCodeAt(0)));
  if (images.length !== 8 || images.length !== set.names.length) throw Error('Invalid lineup');
  return { set, images };
});
if (!trays.length) throw Error('Missing characters');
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
    card.onclick = () => update(roster.includes(person) ? roster.filter(p => p !== person) : [...roster, person]);
    section.querySelector('.grid').append(card);
    return person;
  });
  load.onclick = () => {
    update(members);
    note(set.title + ' selected. Use Undo to go back.');
  };
  groups.push({ set, section, load, members });
  select('#collection').append(section);
}

const library = groups.flatMap(g => g.members);
select('#top').onclick = () => window.scrollTo(0, 0);
select('#tips').onclick = () => select('dialog').showModal();
select('#clear').onclick = () => update([]);
select('#back').onclick = () => {
  roster = history.pop();
  update();
};
select('#mix').onclick = () => {
  const pool = library.slice();
  update(Array.from({length: 8}, () => pool.splice(Math.floor(Math.random() * pool.length), 1)[0]));
};
select('#download').onclick = () => {
  const data = pack(roster.map(p => p.data));
  const link = document.createElement('a');
  link.download = 'residents.lpr';
  link.href = URL.createObjectURL(new Blob([data], {type: 'application/octet-stream'}));
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(link.href), 30000);
  note('Save as residents.lpr. See How to use for the SD path.');
};
select('#search').oninput = event => {
  const query = event.target.value.trim().toLowerCase();
  for (const { set, section, load, members } of groups) {
    for (const p of members) p.card.hidden = !(p.name + ' ' + set.title).toLowerCase().includes(query);
    section.hidden = members.every(p => p.card.hidden);
    load.hidden = members.some(p => p.card.hidden);
  }
  select('#empty').hidden = groups.some(g => !g.section.hidden);
};

// A short mixed lineup leaves space to try adding residents on first use.
roster = ['Corgi', 'Street Mime', 'Night Witch', 'Dino Hood Kid', 'Crowned Princess', 'Fox']
  .map(name => library.find(p => p.name === name)).filter(Boolean);
update();
select('#failure').hidden = true;
select('main').hidden = false;
