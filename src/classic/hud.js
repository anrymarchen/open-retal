'use strict';
// Head-up display, positions measured on the original.
if (typeof require === 'function') var { setPixel, drawText, blit } = require('./draw');
if (typeof require === 'function') var { outsideZone } = require('./range');
if (typeof require === 'function') var { basis, viewRules } = require('./world');

const WHITE = 15;
// Half width of the sight circle's pixels for each row above or below centre.
const RING = [[8], [8], [8], [7], [7], [6], [5], [3, 4], [0, 1, 2]];
const SIGHT = { x: 160, y: 52 };
// The ring of the air weapons: columns from the centre, both sides, by rows above or below it.
const BIG_RING = [[18], [18], [18], [18], [18], [17], [17], [17], [16], [16], [15], [14], [14], [13], [11, 12], [10], [8, 9], [5, 6, 7], [0, 1, 2, 3, 4]];
// The W at its middle, measured on the owner's picture of the original: from the row above the
// centre down, columns both sides. Short flat tips, two Vs that share the middle, and level wings
// that run out past the ring, two pixels clear of the tips.
const W_MARK = [[0, 6, 7, 8, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20], [1, 5], [2, 4], [3]];
// Target marker, measured from the left and top of its 12 pixel square: the points of the ring
// round it when a launch is ready, for one quarter.
const READY = [[5, -2], [4, -1], [2, 1], [1, 2], [-1, 4], [-2, 5]];
const ROWS_PER_DEGREE = 5.6;

const altitudeFeet = (units) => Math.max(0, (Math.round(units) - 20) * 4);
// Columns A..H run east, rows 1..8 north, 8192 units each; game position 0 is
// the west and south edge of column E and row 5.
const sectorName = (x, z) => {
  const n = (v) => ((Math.floor(v / 8192) + 4) % 8 + 8) % 8;
  return `${n(z) + 1}${'ABCDEFGH'[n(x)]}`;
};
const pad = (v, n) => String(Math.max(0, Math.round(v))).padStart(n, '0');

// Sight of the selected weapon: 'gun' ring, 'air' ring with a W, or a 'cross'.
function sight(px, kind, mask) {
  const put = (dx, dy) => setPixel(px, SIGHT.x + dx, SIGHT.y + dy, WHITE, mask);
  if (kind === 'cross') {
    for (let d = -20; d <= 20; d++) put(d, 0);
    for (let d = -20; d <= 19; d++) put(0, d);
    return;
  }
  const ring = kind === 'air' ? BIG_RING : RING, r = ring.length - 1;
  for (let dy = -r; dy <= r; dy++) for (const dx of ring[Math.abs(dy)]) { put(dx, dy); put(-dx, dy); }
  if (kind === 'air') {
    W_MARK.forEach((columns, row) => columns.forEach((dx) => { put(dx, row - 1); put(-dx, row - 1); }));
    return;
  }
  for (let d = 9; d <= 11; d++) { put(0, -d); put(0, d); put(-d, 0); put(d, 0); }
}

// Marker of the locked target, and the flashing cross when it is very near.
function marker(px, state, mask) {
  const { clock, hud: { target, ready, near } } = state.combat;
  if (!target) return;
  const d = [target.x - state.x, -target.y - state.altitude, target.z - state.z];
  const [x, y, z] = basis(state).map((m) => m[0] * d[0] + m[1] * d[1] + m[2] * d[2]);
  if (z < 64) return;
  if (near && Math.floor(clock / 25) % 2) {
    for (let i = 0; i <= 96; i++) {
      const row = 16 + Math.round(i * 75 / 96);
      setPixel(px, 112 + i, row, WHITE, mask);
      setPixel(px, 208 - i, row, WHITE, mask);
    }
  }
  const { CAMERA } = viewRules();
  const sx = Math.floor(CAMERA.cx + x * CAMERA.fx / z), sy = Math.floor(CAMERA.cy - y * CAMERA.fy / z);
  if (sx < 120 || sx >= 194 || sy < -6 || sy >= 110) return;
  const put = (a, b) => setPixel(px, sx - 5 + a, sy - 6 + b, WHITE, mask);
  for (let i = 0; i < 12; i++) { put(i, 0); put(i, 11); put(0, i); put(11, i); }
  if (ready && Math.floor(clock / 50) % 2) {
    for (const [a, b] of READY) { put(a, b); put(11 - a, b); put(a, 11 - b); put(11 - a, 11 - b); }
  }
}

function ladder(px, font, state, mask) {
  const b = -state.bank * Math.PI / 180, c = Math.cos(b), s = Math.sin(b);
  const inside = (x, y) => x > 90 && x < 230 && y > 19 && y < 98;
  const put = (x, y) => { if (inside(x, y)) setPixel(px, x, y, WHITE, mask); };
  for (let level = -90; level <= 90; level += 10) {
    const dy = -(level - state.pitch) * ROWS_PER_DEGREE;
    if (Math.abs(dy) > 45) continue;
    const off = Math.round(dy);
    const at = (dx) => [Math.round(SIGHT.x + dx * c - off * s), Math.round(SIGHT.y + dx * s + off * c)];
    for (let dx = -28; dx <= 28; dx += 0.5) put(...at(dx));
    const [x, y] = at(-28);
    if (inside(x, y + 4)) drawText(px, font, pad(Math.abs(level) / 10, 2), x, y + 4, WHITE, mask);
  }
}

// The way back to the war zone: the bearing of the middle of the map, in the game's 1024 steps.
function bearingBack(x, z) {
  const step = Math.ceil(Math.atan2(-x, -z) / (2 * Math.PI) * 1024);
  return Math.floor(((step + 1024) % 1024) * 360 / 1024);
}

// The HUD's glass is part of the cockpit: it stays when the symbols on it die.
function hudFrame(data, px, mask) {
  // Two straight runs on each edge, corner pieces and the bottom bar.
  for (let x = 96; x < 224; x++) { setPixel(px, x, 6, 12, mask); setPixel(px, x, 7, 0, mask); }
  for (let y = 16; y < 104; y++) {
    for (const [x, c] of [[87, 12], [88, 0], [231, 0], [232, 12]]) setPixel(px, x, y, c, mask);
  }
  blit(px, data.cornerLeft, 88, 7, 3, mask);
  blit(px, data.cornerRight, 224, 7, 3, mask);
  blit(px, data.hudBar, 88, 104, 3, mask);
}

// The way back, flashing, from outside the war zone.
function vector(data, state, px, mask) {
  const combat = state.combat, font = data.font;
  if (!combat || Math.floor(combat.clock / 32) % 2 === 0) {
    drawText(px, font, data.text.vector, 112, 23, WHITE, mask);
    drawText(px, font, pad(bearingBack(state.x, state.z), 4), 140, 23, WHITE, mask);
    drawText(px, font, data.text.forZone, 160, 23, WHITE, mask);
  }
}

function drawHud(data, state, px, mask) {
  const font = data.font;
  const box = (text, x, y) => {
    const w = 4 * text.length + 7;
    for (let i = 0; i < w; i++) { setPixel(px, x + i, y, WHITE, mask); setPixel(px, x + i, y + 8, WHITE, mask); }
    for (let i = 1; i < 8; i++) { setPixel(px, x, y + i, WHITE, mask); setPixel(px, x + w - 1, y + i, WHITE, mask); }
    drawText(px, font, text, x + 4, y + 2, WHITE, mask);
  };
  const combat = state.combat;
  hudFrame(data, px, mask);
  if (combat && combat.hudDead) {
    if (outsideZone(state.x, state.z)) vector(data, state, px, mask); // still shown in the original
    return;
  }
  ladder(px, font, state, mask);
  sight(px, combat ? combat.hud.sight : 'gun', mask);
  if (combat) marker(px, state, mask);
  box(pad(((state.heading % 360) + 360) % 360, 4), 148, 10);
  box(pad(state.speed, 5), 92, 47);
  box(pad(altitudeFeet(state.altitude), 5), 200, 47);
  const g = state.g === undefined ? 1 : state.g;
  drawText(px, font, `G ${g < 0 ? '-' : '+'}${Math.abs(g).toFixed(1)}`, 92, 82, WHITE, mask);
  const weapon = combat ? `${combat.hud.count} ${data.names.hud[combat.weapon]}` : `${pad(state.ammo === undefined ? 1760 : state.ammo, 4)} ${state.weapon || 'CANNON'}`;
  drawText(px, font, weapon, 92, 88, WHITE, mask);
  if (outsideZone(state.x, state.z)) {
    vector(data, state, px, mask);
  } else drawText(px, font, `SECTOR ${sectorName(state.x, state.z)}`, 144, 97, WHITE, mask);
  // Devices in use, in fixed places.
  [['gear', 'GEAR'], ['flaps', 'FLAPS'], ['brakes', 'BRAKES'], ['auto', 'AUTO']].forEach(([name, text], i) => {
    if (state.lamps && state.lamps[name] && state.lamps[name] !== 7) drawText(px, font, text, 200, 82 + 6 * i, WHITE, mask);
  });
}
if (typeof module !== 'undefined') module.exports = { drawHud, altitudeFeet, sectorName, bearingBack };
