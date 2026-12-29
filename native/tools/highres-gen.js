'use strict';
// Writes native/src/highres/shared.h from the JavaScript: the shader text, the look numbers, the
// renderer's constants and the pictures' presets. Run it when they change:
//   node native/tools/highres-gen.js
// highres-gen.test.js fails when the header and the JavaScript differ.
const fs = require('fs'), path = require('path'), vm = require('vm');
const root = path.join(__dirname, '..', '..');
const OUT = path.join(root, 'native/src/highres/shared.h');

// A module's top level names, also the ones it does not export.
function namesOf(file, names) {
  const full = path.join(root, file);
  const load = (id) => require(id.startsWith('.') ? path.join(path.dirname(full), id) : id);
  const context = vm.createContext({ require: load, module: { exports: {} } });
  return vm.runInContext(`${fs.readFileSync(full, 'utf8')}\n;({ ${names} })`, context);
}

function header() {
  const scene = namesOf('src/highres/scene.js', 'SHADOW_COLOUR, CLOUD_COLOUR, PALETTE_FROM, MARK_BIAS, LINE_WIDTH, FAINTEST');
  const looks = namesOf('src/highres/looks.js', 'LOOKS, CLUTTER_REACH, FAR_FADE, LOOK_COMMON, LOOK_SKY_VERTEX, LOOK_SKY_FRAGMENT, LOOK_VERTEX, LOOK_FRAGMENT');
  const renderer = namesOf('src/highres/renderer.js', 'SOFT_PASSES, SOFT_SPREAD, SEE_THROUGH, BACKGROUND_VERTEX, BACKGROUND_FRAGMENT, VERTEX, FRAGMENT');
  const soft = require(path.join(root, 'src/highres/soft.js'));
  const wall = require(path.join(root, 'src/highres/wall.js'));
  const { settings } = require(path.join(root, 'src/menu/menu.js'));

  const out = ['// Made by native/tools/highres-gen.js from src/highres and src/menu. Do not edit.'];
  // Without the first line, "#version 300 es": the program puts the one it needs in front.
  const shader = (name, text) => {
    const [first, ...lines] = text.replace(/\r/g, '').split('\n');
    if (first !== '#version 300 es') throw new Error(`${name}: no #version 300 es`);
    out.push(`static const char ${name}[] =`, ...lines.map((l) => `  ${JSON.stringify(`${l}\n`)}`));
    out[out.length - 1] += ';';
  };
  shader('BACKGROUND_VERTEX', renderer.BACKGROUND_VERTEX);
  shader('BACKGROUND_FRAGMENT', renderer.BACKGROUND_FRAGMENT);
  shader('PLAIN_VERTEX', renderer.VERTEX);
  shader('PLAIN_FRAGMENT', renderer.FRAGMENT);
  shader('LOOK_SKY_VERTEX', looks.LOOK_SKY_VERTEX);
  shader('LOOK_SKY_FRAGMENT', looks.LOOK_SKY_FRAGMENT);
  shader('LOOK_VERTEX', looks.LOOK_VERTEX);
  shader('LOOK_FRAGMENT', looks.LOOK_FRAGMENT);
  shader('SHALLOWS_VERTEX', soft.VERTEX);
  shader('SHALLOWS_FRAGMENT', looks.LOOK_COMMON + soft.SHALLOWS_BODY);
  shader('CLOUD_VERTEX', soft.CLOUD_VERTEX);
  shader('CLOUD_FRAGMENT', looks.LOOK_COMMON + soft.CLOUD_BODY);
  shader('WALL_VERTEX', wall.VERTEX);
  shader('WALL_FRAGMENT', wall.FRAGMENT);

  const num = (v) => `#define ${v[0]} ${v[1]}`;
  out.push(...Object.entries({
    FACE_SHADOW_COLOUR: scene.SHADOW_COLOUR, FACE_CLOUD_COLOUR: scene.CLOUD_COLOUR, PALETTE_FROM: scene.PALETTE_FROM,
    MARK_BIAS: scene.MARK_BIAS, LINE_WIDTH: scene.LINE_WIDTH, FAINTEST: scene.FAINTEST,
    SOFT_PASSES: renderer.SOFT_PASSES, SOFT_SPREAD: renderer.SOFT_SPREAD, SEE_THROUGH: renderer.SEE_THROUGH,
    CLUTTER_REACH: looks.CLUTTER_REACH, FAR_FADE_FROM: looks.FAR_FADE[0], FAR_FADE_TO: looks.FAR_FADE[1],
  }).map(num));

  const triple = (v) => `{ ${(v || [0, 0, 0]).join(', ')} }`;
  const ids = Object.keys(looks.LOOKS);
  out.push('typedef struct {', '  const char *id, *name;',
    '  double haze_clear, faithful, sun[2], sun_colour[3], glow, disc;', '  int own_sky; // horizon and zenith are the look\'s own',
    '  double horizon[3], zenith[3], haze, haze_limit, light, tint[3], texture, wreck, water, shadow;', '} Look;',
    `enum { LOOK_COUNT = ${ids.length} };`, 'static const Look LOOKS[LOOK_COUNT] = {');
  for (const id of ids) {
    const k = looks.LOOKS[id];
    out.push(`  { ${JSON.stringify(id)}, ${JSON.stringify(k.name)}, ${k.hazeClear || 0}, ${k.faithful || 0}, { ${k.sun.join(', ')} }, ${triple(k.sunColour)}, ${k.glow}, ${k.disc},`,
      `    ${+!!(k.horizon && k.zenith)}, ${triple(k.horizon)}, ${triple(k.zenith)}, ${k.haze}, ${k.hazeLimit}, ${k.light}, ${triple(k.tint)}, ${k.texture}, ${k.wreck}, ${k.water}, ${k.shadow} },`);
    if (!!k.horizon !== !!k.zenith) throw new Error(`${id}: horizon without zenith`);
  }
  out.push('};');

  // Each picture's settings before the player changes any: original, then the looks, then random.
  const pictures = ['original', ...ids, 'random'];
  out.push('typedef struct { int full, unlimited, shadows, shallows, ground, clouds, turn; } Preset;',
    `enum { PICTURE_COUNT = ${pictures.length} };`, `static const char *const PICTURE_IDS[PICTURE_COUNT] = { ${pictures.map((p) => JSON.stringify(p)).join(', ')} };`,
    'static const Preset PRESETS[PICTURE_COUNT] = {');
  for (const p of pictures) {
    const s = settings({ advanced: {} }, p);
    out.push(`  { ${+(s.resolution === 'full')}, ${+(s.distance === 'unlimited')}, ${+s.shadows}, ${+s.shallows}, ${+s.ground}, ${+s.clouds}, ${+s.turn} }, // ${p}`);
  }
  out.push('};');
  return `${out.join('\n')}\n`;
}

module.exports = { header, OUT };
if (require.main === module) {
  fs.writeFileSync(OUT, header());
  console.log(`wrote ${path.relative(root, OUT)}`);
}
