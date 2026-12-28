// Only the current scenery and two props have live elements. Changing scenery
// keeps the character list intact. The pack encoder stores the scene ID on save.
const scenes = [
  ['classic', 'Classic'],
  ['market', 'Market Day', 'sails', 'sky-balloon-lift'],
  ['sky', 'Sky Islands', 'airship-cozy', 'sky-balloon-lift'],
  ['night', 'Lantern Lane', 'wish-sky-lantern', 'wish-sky-lantern'],
];

function setupWorlds(remember) {
  const park = select('#park');
  const button = select('#motion');
  const dialog = select('dialog');
  const reduced = matchMedia('(prefers-reduced-motion: reduce)');
  let playing = !reduced.matches;
  let visible = false;
  let world = 1;

  function refresh() {
    const running = playing && !document.hidden && !dialog.open && visible;
    park.classList.toggle('running', running);
    select('#motion-label').textContent = playing ? 'Motion on' : 'Motion off';
    button.title = playing ? 'Turn motion off' : 'Turn motion on';
    button.setAttribute('aria-label', button.title);
    button.querySelector('use').setAttribute('href', playing ? '#pause' : '#play');
  }

  function show(index) {
    world = (index + scenes.length) % scenes.length;
    const [scene, label, ...pieces] = scenes[world];
    park.dataset.scene = scene;
    select('#world-name').textContent = label;
    const images = [scene, ...pieces].map((name, i) => {
      const image = new Image();
      image.alt = '';
      image.className = ['vista', 'piece first', 'piece second'][i];
      image.src = 'data:image/webp;base64,' + scenery[name];
      return image;
    });
    select('#diorama').replaceChildren(...images);
  }

  select('#prev').onclick = () => { remember(); show(world - 1); };
  select('#next').onclick = () => { remember(); show(world + 1); };
  button.onclick = () => { remember(); playing = !playing; refresh(); };
  reduced.addEventListener('change', () => { playing = !reduced.matches; refresh(); });
  new IntersectionObserver(entries => {
    visible = entries[entries.length - 1].isIntersecting;
    refresh();
  }).observe(park);
  document.addEventListener('visibilitychange', refresh);
  dialog.addEventListener('close', refresh);
  select('#tips').onclick = () => { dialog.showModal(); refresh(); };
  show(world);
  refresh();
  return {
    get: () => ({world, still: !playing}),
    set: choice => {
      playing = !choice.still;
      if (world !== choice.world) show(choice.world);
      refresh();
    }
  };
}
