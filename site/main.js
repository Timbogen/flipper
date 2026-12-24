// A bundle of the three.js parts named below. After using a new one, run
// python3 site/tools/build.py vendor
import * as THREE from './assets/three.js';
import { GLTFLoader, MeshoptDecoder } from './assets/three.js';

const $ = (s) => document.querySelector(s);
const canvas = $('#space');
const calm = matchMedia('(prefers-reduced-motion: reduce)').matches;
// Phones scroll the page before scripts hear about it, so a canvas fixed to the
// screen lags behind. There it is part of the page instead, taller than the
// screen by OVER px above and the rest of SPARE below, and moves along whenever a
// frame is drawn. index.html decides on touch and keeps the height constant.
const touch = document.documentElement.classList.contains('touch'), OVER = 160, SPARE = 440;
const lerp = (a, b, t) => a + (b - a) * t;
const clamp = (v, a = 0, b = 1) => Math.min(b, Math.max(a, v));
const smooth = (a, b, v) => { const t = clamp((v - a) / (b - a)); return t * t * (3 - 2 * t); };

// ---------------------------------------------------------------- the game
// game/flipper.c compiled to WebAssembly. See tools/web.c.
const W = 720, H = 1540, LEFT = 1, RIGHT = 2, START = 4, LAUNCH = 8;
async function loadGame() {
  const wasi = new Proxy({}, { get: () => () => 8 });   // no files, no clock
  const { instance } = await WebAssembly.instantiateStreaming(fetch('assets/void.wasm'), { wasi_snapshot_preview1: wasi });
  const game = instance.exports;
  game._initialize?.();
  game.init();
  game.skip(150);
  return game;
}

// --------------------------------------------------------- stippled space
// The planet uses the same light, bands and rings as the game's title screen.
const space = new THREE.ShaderMaterial({
  depthTest: false, depthWrite: false,
  uniforms: {
    size: { value: new THREE.Vector2() }, cell: { value: 2 }, time: { value: 0 }, scroll: { value: 0 },
    planets: { value: [new THREE.Vector3(), new THREE.Vector3()] }, paper: { value: new THREE.Vector2() },
    quiet: { value: Array.from({ length: 8 }, () => new THREE.Vector4()) },
  },
  vertexShader: 'void main() { gl_Position = vec4(position.xy, 0., 1.); }',
  fragmentShader: `
    uniform vec2 size, paper; uniform vec3 planets[2]; uniform vec4 quiet[8]; uniform float cell, time, scroll;
    float noise(ivec2 p) {
      uint x = uint(p.x + 4096) + uint(p.y + 65536) * 8192u;
      x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
      return float(x & 65535u) / 65536.;
    }
    void main() {
      ivec2 c = ivec2(floor(vec2(gl_FragCoord.x, size.y - gl_FragCoord.y) / cell));
      ivec2 s = c + ivec2(0, int(scroll / cell));
      float star = noise(s), lit = 0.;
      if (star < .0008 && sin(time * .7 + star * 90000.) > -.75) lit = 1.;
      // No stars behind text.
      vec2 at = (vec2(c) + .5) * cell;
      for (int i = 0; i < 8; i++) if (all(greaterThan(at, quiet[i].xy)) && all(lessThan(at, quiet[i].zw))) lit = 0.;
      for (int i = 0; i < 2; i++) {
        float r = floor(planets[i].z / cell);
        ivec2 o = c - ivec2(floor(planets[i].xy / cell));
        if (r < 1. || abs(float(o.x)) > r * 1.8 || abs(float(o.y)) > r * 1.3) continue;
        float u = float(o.x) / r, v = float(o.y) / r, d = 1. - u * u - v * v;
        if (d > 0.) {
          float z = sqrt(d), a = v * 200. + 50. * u - 30. * z + 2. * sin(16. * u + time * .12);
          float albedo = .68 + .18 * sin(a * .11 + time * .05) + .1 * sin(a * .4 - time * .08);
          float glow = (-.65 * u - .65 * v - .39 * z) * albedo + .17 * exp(-z * 18.);
          lit = float(noise(o) < glow || d < 3. / r);
        }
        // Rings pass behind the upper half of the disc and in front of the lower.
        float tilted = v + .25 * u, e = length(vec2(u, tilted / .14));
        if (d < 0. || tilted > 0.) {
          float k = (e - 1.52) / .038, near = floor(k + .5);
          float width = length(vec2(u, tilted / .0196)) / e / r / .038;
          if (near >= 0. && near <= 5. && abs(k - near) < .5 * width) lit = float(noise(o + 77) < .62);
        }
      }
      // White paper with a stippled edge, scrolling with its section.
      float y = (float(c.y) + .5) * cell, edge = 110. * cell / 2.;
      float inside = smoothstep(paper.x - edge * .2, paper.x + edge, y) * (1. - smoothstep(paper.y - edge, paper.y + edge * .2, y));
      ivec2 grain = c - ivec2(0, int(floor(paper.x / cell)));
      if (noise(grain + 311) < inside) lit = 1. - lit;
      gl_FragColor = vec4(vec3(lit), 1.);
    }`,
});

// ------------------------------------------------------------ the cabinet
const PRESS = 3.2;   // button travel in mm
function material(color, roughness = .6, metalness = 0) {
  return new THREE.MeshStandardMaterial({ color, roughness, metalness });
}
const looks = {
  petg: material(0x101114, .6), white: material(0xe9e9e6, .55), red: material(0xc90f15, .32),
  black: material(0x08080a, .35), glass: material(0x040405, .95), steel: material(0xa9acb2, .35, .9), board: material(0x14533a, .55),
};
const lookOf = {
  left_white: 'white', right_white: 'white', flip_left_rim: 'white', flip_left_cap: 'white', flip_right_rim: 'white',
  flip_right_cap: 'white', launch_rim: 'red', launch_cap: 'red', start_rim: 'black', start_cap: 'black', glass: 'glass',
  driver: 'black', gpio: 'black', socket: 'black', buttons: 'black', power: 'black', lead: 'black',
  hdmi: 'steel', ports: 'steel', posts: 'steel', pi: 'board',
};
// How far each layer lifts in the exploded view, in mm.
const layers = {
  shell: { lift: 185, of: 'left right left_white right_white flip_left_rim flip_left_cap flip_right_rim flip_right_cap start_rim start_cap launch_rim launch_cap buttons socket socket_plate' },
  screen: { lift: 55, of: 'glass driver posts' },
  computer: { lift: -25, of: 'pi gpio hdmi ports power' },
  bridges: { lift: -95, of: 'bridge_front bridge_rear' },
  base: { lift: -160, of: 'front_base rear_base splice' },
};
const caps = {
  flip_left_cap: [LEFT, 1, 0], flip_right_cap: [RIGHT, -1, 0], start_cap: [START, 0, -1], launch_cap: [LAUNCH, 0, -1],
};

function buildCabinet(gltf, screenTexture) {
  const spin = new THREE.Group(), body = new THREE.Group();
  body.position.set(0, -44, 141.5);   // centre of the cabinet
  spin.add(body);
  const groups = {}, moving = [];
  const parts = Object.fromEntries(gltf.scene.children.map((node) => [node.name, node]));
  for (const [name, layer] of Object.entries(layers)) {
    const group = groups[name] = new THREE.Group();
    body.add(group);
    for (const part of layer.of.split(' ')) {
      const holder = new THREE.Group();
      parts[part].traverse((o) => { if (o.isMesh) o.material = looks[lookOf[part] || 'petg']; });
      holder.add(parts[part]);
      group.add(holder);
      if (caps[part]) moving.push({ holder, bit: caps[part][0], x: caps[part][1], z: caps[part][2], at: 0 });
    }
  }
  // The lit area, placed on the slope exactly as in cad/elecrow.py.
  const tilt = Math.atan2(30, 283), mid = Math.hypot(283, 30) / 2;
  const screen = new THREE.Mesh(new THREE.PlaneGeometry(108.864, 232.848), new THREE.ShaderMaterial({
    uniforms: { map: { value: screenTexture } },
    vertexShader: 'varying vec2 at; void main() { at = vec2(uv.x, 1. - uv.y); gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.); }',
    fragmentShader: 'uniform sampler2D map; varying vec2 at; void main() { gl_FragColor = vec4(vec3(.012) + min(1., texture2D(map, at).r * 1.08) * vec3(.95, .97, 1.), 1.); }',
  }));
  screen.rotation.x = tilt - Math.PI / 2;
  const w = -1.8;
  screen.position.set(0, 58 + mid * Math.sin(tilt) + w * Math.cos(tilt), -(mid * Math.cos(tilt) - w * Math.sin(tilt)));
  groups.screen.add(screen);
  return { spin, groups, moving };
}

// Strip lights around the cabinet keep black plastic readable on black.
function studio(renderer) {
  const room = new THREE.Scene();
  const strip = (x, y, z, w, h, power) => {
    const light = new THREE.Mesh(new THREE.PlaneGeometry(w, h), new THREE.MeshBasicMaterial({ color: new THREE.Color().setScalar(power), side: THREE.DoubleSide }));
    light.position.set(x, y, z); light.lookAt(0, 0, 0); room.add(light);
  };
  room.background = new THREE.Color(0x0b0b0d);
  strip(-6, 5, 1, 3, 7, 9); strip(7, 2, -1, 2, 7, 7); strip(0, 8, -4, 9, 2.5, 8); strip(2, -3, 8, 8, 2, 1.2);
  const pmrem = new THREE.PMREMGenerator(renderer);
  const map = pmrem.fromScene(room, .03).texture;
  pmrem.dispose();
  return map;
}

// ---------------------------------------------------------------- the page
// Each .stage in the HTML is a slot. The cabinet fits itself into it.
// yaw and pitch in radians, fit is the space in mm the slot has to hold.
const poses = {
  hero: { yaw: -.72, pitch: .68, fit: [330, 330], explode: 0 },
  play: { yaw: 0, pitch: 1.36, fit: [168, 300], explode: 0 },
  inside: { yaw: -.98, pitch: .5, fit: [430, 610], explode: 1 },
  rear: { yaw: -3.72, pitch: .5, fit: [330, 290], explode: 0 },
};
// On wide screens the cabinet travels between the two slots of a pair.
const pairs = [['hero', 'play'], ['inside', 'rear']];
const tagged = [['Shell', 'shell', 72, 66, -270], ['Screen', 'screen', 62, 62, -200], ['Computer', 'computer', 14, 40, -150],
                ['Bridges', 'bridges', 32, 30, -258], ['Base', 'base', 69, 4, -200]];

// The header dissolves into the page with the same 2px grain as the paper edge.
function stippleHeader() {
  const w = 1024, h = 18, tile = document.createElement('canvas'), pen = tile.getContext('2d');
  tile.width = w; tile.height = h;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (Math.random() > smooth(-1, h, y)) pen.fillRect(x, y, 1, 1);
  $('.bar').style.setProperty('--dots', `url(${tile.toDataURL()})`);
}
stippleHeader();
new IntersectionObserver(([big]) => $('.bar').classList.toggle('start', big.isIntersecting), { rootMargin: '-76px 0px 0px' })
  .observe($('.hero .mark'));

// The video waits behind its still picture and loads on the first press.
{
  const video = $('#video'), roll = $('#roll');
  const wait = () => { video.controls = false; roll.hidden = false; };
  wait();
  roll.addEventListener('click', () => { roll.hidden = true; video.controls = true; video.focus(); video.play().catch(wait); });
  video.addEventListener('ended', () => { video.load(); roll.textContent = 'Play again'; wait(); });
}

// Tablets and phones: the section links fold into a menu under the header.
{
  const burger = $('.burger');
  const open = (on) => burger.setAttribute('aria-expanded', on);
  const isOpen = () => burger.getAttribute('aria-expanded') === 'true';
  burger.addEventListener('click', () => open(!isOpen()));
  $('#menu').addEventListener('click', (e) => { if (e.target.closest('a')) open(false); });
  addEventListener('keydown', (e) => { if (e.key === 'Escape' && isOpen()) { open(false); burger.focus(); } });
  $('.bar').addEventListener('focusout', (e) => { if (e.relatedTarget && !e.relatedTarget.closest('.bar')) open(false); });
}

async function main() {
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, powerPreference: 'high-performance' });
  renderer.autoClear = false;
  const [game, gltf] = await Promise.all([
    loadGame(), new GLTFLoader().setMeshoptDecoder(MeshoptDecoder).loadAsync('assets/void.glb'),
  ]);

  const picture = new THREE.DataTexture(new Uint8Array(W * H), W, H, THREE.RedFormat);
  picture.minFilter = THREE.LinearMipmapLinearFilter;
  picture.magFilter = THREE.LinearFilter;
  picture.generateMipmaps = true;
  picture.anisotropy = renderer.capabilities.getMaxAnisotropy();
  function showGame() {
    const from = new Uint8Array(game.memory.buffer, game.pixels(), W * H), to = picture.image.data;
    for (let i = 0; i < from.length; i++) to[i] = from[i] ? 255 : 0;
    picture.needsUpdate = true;
  }
  showGame();

  const cabinet = buildCabinet(gltf, picture);
  const scene = new THREE.Scene();
  scene.environment = studio(renderer);
  const key = new THREE.DirectionalLight(0xffffff, 1.5);
  key.position.set(-3, 6, 4);
  scene.add(cabinet.spin, key);
  const backdrop = new THREE.Scene();
  const quad = new THREE.Mesh(new THREE.PlaneGeometry(2, 2), space);
  quad.frustumCulled = false;
  backdrop.add(quad);
  const DIST = 1000, camera = new THREE.PerspectiveCamera(30, 1, 300, 2000);
  camera.position.z = DIST;
  const viewMm = 2 * DIST * Math.tan(THREE.MathUtils.degToRad(15));

  const slots = Object.fromEntries([...document.querySelectorAll('[data-slot]')].map((el) => [el.dataset.slot, el]));
  const planets = [...document.querySelectorAll('[data-planet]')], paper = $('[data-paper]'), footer = $('footer');
  const texts = document.querySelectorAll('.words, .trio, .wide, .figures, .columns, .note, main > section > h2');
  const tags = $('#tags');
  const tagEls = tagged.map(([name]) => { const s = document.createElement('span'); s.textContent = name; tags.append(s); return s; });
  const wide = matchMedia('(min-width: 821px)');

  let vw = 0, vh = 0, top = 0;   // the canvas: its size and its upper edge on the screen
  function resize() {
    vw = canvas.clientWidth; vh = canvas.clientHeight;
    const ratio = Math.min(devicePixelRatio, 2);
    renderer.setPixelRatio(ratio);
    renderer.setSize(vw, vh, false);
    space.uniforms.size.value.set(vw * ratio, vh * ratio);
    space.uniforms.cell.value = 2 * ratio;
  }
  // Resizing empties the canvas, so draw again before the browser shows it.
  let running = false;
  new ResizeObserver(() => { resize(); if (running) frame(performance.now()); }).observe(canvas);
  resize();

  // Dragging turns the cabinet, and it eases back when released.
  const turn = { x: 0, y: 0, held: false }, tilt = { x: 0, y: 0, tx: 0, ty: 0 };
  for (const el of Object.values(slots)) {
    let px = 0, py = 0;
    el.addEventListener('pointerdown', (e) => { turn.held = true; px = e.clientX; py = e.clientY; el.setPointerCapture(e.pointerId); });
    el.addEventListener('pointermove', (e) => {
      if (!turn.held) return;
      turn.y += (e.clientX - px) * .008; turn.x = clamp(turn.x + (e.clientY - py) * .005, -.6, .6);
      px = e.clientX; py = e.clientY;
    });
    for (const end of ['pointerup', 'pointercancel']) el.addEventListener(end, () => { turn.held = false; });
  }
  if (!calm && !touch) addEventListener('pointermove', (e) => { tilt.tx = e.clientX / vw - .5; tilt.ty = e.clientY / vh - .5; });

  // ------------------------------------------------------------ controls
  let human = false, held = 0;
  const take = $('#take'), pads = $('#pads');
  function control(on) {
    human = on; held = 0;
    game.control(on ? 1 : 0);
    take.textContent = on ? 'Back to autopilot' : 'Take over';
    pads.hidden = !on;
  }
  function press(bit, down) { held = down ? held | bit : held & ~bit; game.input(held); }
  // On a phone the table sits below the text, so bring it and its buttons up.
  const showTable = () => slots.play.parentElement.scrollIntoView({ block: 'start' });
  take.addEventListener('click', () => { control(!human); take.blur(); if (human && !wide.matches) showTable(); });
  $('[data-play]').addEventListener('click', (e) => {
    if (!human) control(true);
    if (!wide.matches) { e.preventDefault(); showTable(); }
  });
  const keys = { ArrowLeft: LEFT, ArrowRight: RIGHT, Space: LAUNCH, ArrowDown: LAUNCH, Enter: START };
  for (const type of ['keydown', 'keyup']) addEventListener(type, (e) => {
    const bit = keys[e.code];
    if (!human || !bit || e.metaKey || e.ctrlKey || e.altKey) return;
    if (type === 'keyup') { press(bit, false); return; }
    if (!playable() || e.target.closest('a, button, video')) return;
    e.preventDefault();
    if (!e.repeat) press(bit, true);
  });
  addEventListener('blur', () => { held = 0; game.input(0); });
  for (const b of pads.children) {
    const bit = +b.dataset.key;
    const set = (down) => {
      // Launch doubles as start once the last ball is gone.
      if (bit === LAUNCH && down && !game.playing()) { press(START, true); press(START, false); return; }
      b.classList.toggle('down', down); press(bit, down);
    };
    b.addEventListener('pointerdown', (e) => { e.preventDefault(); b.setPointerCapture(e.pointerId); set(true); });
    for (const end of ['pointerup', 'pointercancel', 'lostpointercapture']) b.addEventListener(end, () => set(false));
    b.addEventListener('contextmenu', (e) => e.preventDefault());
  }
  function playable() {
    const r = slots.play.getBoundingClientRect();
    return Math.min(r.bottom, innerHeight) - Math.max(r.top, 0) > r.height * .5;
  }

  // ------------------------------------------------------------- drawing
  function place(name) {
    const r = slots[name].getBoundingClientRect(), p = poses[name];
    const room = name === 'inside' && !wide.matches ? .8 : 1;   // leave a margin for the tags
    let explode = p.explode;
    if (explode && !calm) {
      // Comes apart once half of it is in view, and stays apart until it leaves.
      const screen = touch ? vh - SPARE : innerHeight, off = (r.top + r.height / 2 - screen / 2) / screen;
      explode = off > 0 ? smooth(.52, .1, off) : smooth(.95, .3, -off);
    }
    return { x: r.left + r.width * room / 2 + (name === 'inside' && wide.matches ? -r.width * .05 : 0), y: r.top - top + r.height / 2,
      scale: Math.min(r.width * room / p.fit[0], r.height / p.fit[1]), yaw: p.yaw, pitch: p.pitch, explode, name };
  }
  function between(a, b) {
    const t = smooth(.22, .78, (innerHeight / 2 - a.y) / (b.y - a.y)), mix = { name: t < .5 ? a.name : b.name };
    for (const k of ['x', 'y', 'scale', 'yaw', 'pitch', 'explode']) mix[k] = lerp(a[k], b[k], t);
    return mix;
  }
  const point = new THREE.Vector3();
  function draw(at, now) {
    const play = at.name === 'play', loose = play ? .25 : 1;
    const bob = calm || play ? 0 : Math.sin(now * .8) * 4;
    cabinet.spin.rotation.set(at.pitch + (turn.x + tilt.y * .1) * loose, at.yaw + turn.y + tilt.x * .22 * loose, 0);
    cabinet.spin.position.y = bob;
    for (const [name, layer] of Object.entries(layers)) cabinet.groups[name].position.y = layer.lift * at.explode;
    camera.aspect = vw / vh;
    camera.zoom = at.scale * viewMm / vh;
    camera.setViewOffset(vw, vh, vw / 2 - at.x, vh / 2 - at.y, vw, vh);
    renderer.clearDepth();
    renderer.render(scene, camera);
    if (at.name === 'inside') placeTags(at);
  }
  function placeTags(at) {
    const r = slots.inside.getBoundingClientRect();
    tags.classList.toggle('on', at.explode > .8);
    tagged.forEach(([, layer, x, y, z], i) => {
      point.set(x, y, z);
      cabinet.groups[layer].localToWorld(point).project(camera);
      const px = (point.x + 1) / 2 * vw - r.left, py = (1 - point.y) / 2 * vh + top - r.top, el = tagEls[i];
      el.style.setProperty('--w', Math.max(12, r.width - px - el.lastTextWidth) + 'px');
      el.style.transform = `translateY(${Math.round(py - 9)}px)`;
    });
  }
  document.fonts.ready.then(() => {
    const pen = document.createElement('canvas').getContext('2d');
    pen.font = '18.75px "VOID Pixel"';
    for (const el of tagEls) el.lastTextWidth = pen.measureText(el.textContent.toUpperCase()).width + 10;
  });
  for (const el of tagEls) el.lastTextWidth = 90;

  let last = performance.now(), clock = 0, owed = 0;
  function tick(ms) {
    requestAnimationFrame(tick);
    frame(ms);
  }
  function frame(ms) {
    const dt = clamp((ms - last) / 1000, 0, .05);
    last = ms;
    if (!calm) clock += dt;
    const ease = 1 - Math.exp(-dt * 5);
    tilt.x += (tilt.tx - tilt.x) * ease; tilt.y += (tilt.ty - tilt.y) * ease;
    if (!turn.held) { turn.x -= turn.x * ease * .5; turn.y -= turn.y * ease * .5; }

    // Whole cells keep the grain still while the canvas moves over the page.
    let start = 0;
    if (touch) {
      const end = footer.getBoundingClientRect().bottom + scrollY - vh;
      start = Math.floor(clamp(scrollY - OVER, 0, end) / 2) * 2;
      top = start - scrollY;
      canvas.style.transform = `translateY(${start}px)`;
    }

    // Where the cabinet is needed right now.
    const views = [];
    for (const [a, b] of pairs) {
      const A = place(a), B = place(b);
      if (wide.matches && !touch) views.push(between(A, B)); else views.push(A, B);
    }
    const seen = views.filter((v) => { const m = v.scale * 300; return v.y > -m && v.y < vh + m; });

    // A visitor's game waits while they read elsewhere.
    if (seen.length && (human ? playable() : !calm)) {
      owed += dt;
      if (owed > (touch && !human ? 1 / 40 : 1 / 75)) { game.frame(owed); owed = 0; showGame(); }
    }
    const down = game.buttons();
    for (const m of cabinet.moving) {
      m.at += ((down & m.bit ? 1 : 0) - m.at) * (1 - Math.exp(-dt * 38));
      m.holder.position.set(m.x * m.at * PRESS, 0, m.z * m.at * PRESS);
    }

    const u = space.uniforms, ratio = renderer.getPixelRatio();
    u.time.value = clock; u.scroll.value = (touch ? start : scrollY * .35) * ratio;
    planets.forEach((el, i) => {
      const r = el.getBoundingClientRect(), drift = i || touch ? 0 : scrollY * .25;
      u.planets.value[i].set((r.left + r.width / 2 - tilt.x * 14) * ratio, (r.top - top + r.height / 2 + drift - tilt.y * 14) * ratio, r.width / 2 * ratio);
    });
    let hole = 0;
    for (const el of texts) {
      const r = el.getBoundingClientRect();
      if (hole < 8 && r.bottom > top && r.top < top + vh) u.quiet.value[hole++].set(r.left - 12, r.top - top - 12, r.right + 12, r.bottom - top + 12).multiplyScalar(ratio);
    }
    while (hole < 8) u.quiet.value[hole++].set(0, 0, 0, 0);
    const p = paper.getBoundingClientRect();
    u.paper.value.set((p.top - top) * ratio, (p.bottom - top) * ratio);
    renderer.render(backdrop, camera);
    for (const v of seen) draw(v, clock);
  }
  // Prepare the shaders in the background, so that the loading bar keeps moving.
  await Promise.all([renderer.compileAsync(scene, camera), renderer.compileAsync(backdrop, camera)]);
  last = performance.now();
  running = true;
  tick(last);
  document.documentElement.classList.remove('loading', 'locked');
  document.documentElement.classList.add('ready');
}

main().catch((error) => {
  console.error(error);
  document.documentElement.className = 'flat';
});
