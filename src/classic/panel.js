'use strict';
// Cockpit panel: the art, then gauges and the three small screens.
if (typeof require === 'function') var { setPixel, drawText, blit } = require('./draw');
if (typeof require === 'function') var { outsideZone } = require('./range');

const TOP = 112, RED = 10, GREEN = 5, AMBER = 9;
const FUE = [114, 122, 125, 126]; // the FUE lamp's letters
// Ten segments, four pixel rows each; colour depends on the segment's zone.
const zones = (low, mid, high, split) => (i) => (i < split[0] ? low : i < split[1] ? mid : high);
const GAUGES = [
  { y: 120, rows: [zones(6, 5, 4, [2, 8]), zones(13, 12, 9, [2, 8]), zones(6, 5, 10, [2, 8]), zones(2, 2, 4, [2, 8])] },
  { y: 126, rows: [zones(4, 6, 5, [2, 4]), zones(9, 13, 12, [2, 4]), zones(10, 6, 5, [2, 4]), zones(4, 2, 2, [2, 4])] },
];
const segments = (fraction) => Math.max(0, Math.min(10, Math.floor(fraction * 10 + 1e-9)));
// Ring of marks round the map's centre: [row, offsets from the centre column].
const COMPASS = [[-7, -2, 0, 2], [-6, -4, -3, 0, 3, 4], [-5, -5, 5], [-4, -6, 6], [-3, -6, 6], [-2, -7, 7], [0, -7, -6, 0, 7],
  [2, -7, 7], [3, -6, 6], [4, -6, 6], [5, -5, 5], [6, -4, -3, 0, 3, 4], [7, -2, 0, 2]];
// Ammunition counts at the stations of the weapons page.
const STATIONS = [[132, 179], [140, 171], [148, 165], [160, 163], [172, 165], [180, 171], [188, 179]];

// Lamps that light by turning their grey letters green: [x0, y0, x1, y1].
const LAMPS = {
  stall: [35, 117, 53, 121], gear: [3, 157, 17, 161], flaps: [3, 168, 17, 172],
  brakes: [3, 179, 17, 183], auto: [3, 190, 17, 194], threat: [260, 126, 284, 130],
};
function light(px, [x0, y0, x1, y1], colour = GREEN) {
  for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) if (px[y * 320 + x] === 1 || px[y * 320 + x] === 2) px[y * 320 + x] = colour;
}

// A lit warning lamp glows: greys round its box, as measured in the original.
function glow(px, [x0, y0, x1, y1]) {
  const row = (y, from, to, colour) => px.fill(colour, y * 320 + x0 + from, y * 320 + x0 + to + 1);
  for (const [y, out] of [[y0 - 3, 1], [y1 + 2, -1]]) { // above and below, brightest nearest the middle
    const at = (step) => y + step * out;
    row(at(0), 3, 8, 2);
    row(at(1), 2, 9, 2); row(at(1), 4, 7, 7); row(at(1), 5, 6, 12);
    row(at(2), 4, 7, 2);
  }
  for (const x of [x0 - 1, x1 + 1]) for (let y = y0; y <= y1; y++) px[y * 320 + x] = y === y0 + 2 ? 7 : 2;
}

// Warning lamps lit red by damage (seen in the original by writing each bit of the damage
// word): the bit, then the letters that light, inside the lamp's box.
const WARNINGS = [[0x01, 193], [0x02, 177], [0x04, 161], [0x08, 129]]
  .map(([bit, box]) => [bit, [box + 1, 122, box + 12, 126]]);

// The two FIRE lamps of structure damage, placed as in the original: red boxes with black
// letters of the game's own font, narrowed to fit: of each letter only the columns named. The cockpit picture is blank there until they light.
// lit: which of the two, 1 the upper, 2 the lower.
// They blink, lit red with black letters, then dark with grey ones.
const BLINK_TICKS = 25;
function drawFire(px, font, lit, clock) {
  const on = Math.floor(clock / BLINK_TICKS) % 2 === 0;
  for (const top of [117, 126].filter((t, i) => lit & (1 << i))) {
    for (let y = top - 1; y <= top + 7; y++) { // the box, in its grey frame
      const edge = y < top || y === top + 7;
      px.fill(edge ? 2 : on ? RED : 0, y * 320 + 93, y * 320 + 107);
      px[y * 320 + 92] = px[y * 320 + 107] = 2;
    }
    let x = 94;
    for (const [letter, columns] of [['F', [0, 1]], ['I', [1]], ['R', [0, 1, 2]], ['E', [0, 1]]]) {
      const rows = font[letter] || [];
      columns.forEach((from, i) => rows.forEach((row, j) => { if (row & (4 >> from)) px[(top + 1 + j) * 320 + x + i] = on ? 0 : 7; }));
      x += columns.length + 1;
    }
  }
}

// The ARM lamp on the left edge, lit when a launch is ready: its bulb and letters brighten.
function lightArm(px) {
  const brighter = (x0, x1, to) => {
    for (let y = 144; y <= 150; y++) for (let x = x0; x <= x1; x++) {
      const at = y * 320 + x;
      if (to[px[at]] !== undefined) px[at] = to[px[at]];
    }
  };
  brighter(8, 13, { 7: 15, 1: 12 });
  brighter(17, 27, { 1: 7 });
}

// Where the map screen starts in the theatre's map picture: 512 units a pixel,
// north up, 144 pixels a row.
function mapOffset(x, z) {
  const u = Math.floor((((x + 32768) % 65536) + 65536) % 65536 / 512);
  const v = Math.floor((((z + 32768) % 65536) + 65536) % 65536 / 512);
  return (224 - v) * 144 + u - 56;
}

const MAP_ROWS = [114, 258];
// A knocked-out display shows grey static that keeps changing, as seen in the original (it copies
// random video memory, B8F3): 7 pixels in 10 black, the rest in the greys, in the shares counted
// there. The three are 64 by 52 from row 146, at x 32, 128 and 224 (B501, B50F, B51D).
const BROKEN = [[1, 32], [2, 128], [4, 224]], NOISE_TICKS = 8;
const STATIC = [[70, 0], [80, 1], [89, 2], [95, 7], [100, 12]]; // up to this share of 100, this colour
function drawBroken(px, broken, clock) {
  let seed = Math.floor(clock / NOISE_TICKS) * 2 + 1;
  const random = () => { seed = (seed * 25173 + 13849) % 65536; return Math.floor((seed * 100) / 65536); };
  for (const [bit, left] of BROKEN) {
    if (!(broken & bit)) continue;
    for (let row = 146; row < 198; row++) {
      for (let x = left; x < left + 64; x++) { const r = random(); px[row * 320 + x] = STATIC.find(([upTo]) => r < upTo)[1]; }
    }
  }
}

function drawMap(data, state, px) {
  const map = data.maps[state.theatre].px, from = mapOffset(state.x, state.z), away = outsideZone(state.x, state.z);
  const column = Math.floor((state.x + 32768) / 512) - 32;
  for (let y = 0; y < 52; y++) {
    for (let x = 0; x < 64; x++) {
      // Only rows 114..257 of the picture are map, and 128 columns with 8 of letters on either
      // side; beyond them, and all over outside the war zone, the screen is black.
      const at = from + y * 144 + x, row = Math.floor(at / 144);
      setPixel(px, 224 + x, 146 + y, !away && column + x >= -8 && column + x < 136 && row >= MAP_ROWS[0] && row < MAP_ROWS[1] ? map[at] : 0);
    }
  }
  for (const [dy, ...offsets] of COMPASS) for (const dx of offsets) setPixel(px, 256 + dx, 171 + dy, 15);
  const h = state.heading * Math.PI / 180;
  for (let d = 8; d <= 23; d++) setPixel(px, Math.round(256 + d * Math.sin(h)), Math.round(171 - d * Math.cos(h)), 15);
}

// Radar contacts on the left screen (original B92C): turned with the plane, 2^(9 - range
// step) units a pixel, shown within 20 pixels; green-white by height against the plane.
function drawContacts(state, px) {
  const combat = state.combat;
  const unit = { 20: 1024, 10: 512, 5: 256, 2: 128 }[combat.range];
  const h = state.heading * Math.PI / 180, sin = Math.sin(h), cos = Math.cos(h);
  const s16 = (v) => (Math.round(v) << 16) >> 16;
  for (const a of [...(combat.aircraft || []), ...(combat.ground || [])]) {
    const dx = s16(a.x / 65536) - state.x, dz = s16(a.z / 65536) - state.z; // not wrapped across the map
    const right = Math.floor((dx * cos - dz * sin) / unit), down = Math.floor(-(dx * sin + dz * cos) / unit);
    if (right * right + down * down < 400) setPixel(px, 64 + right, 173 + down, -a.y / 65536 < state.altitude ? 13 : 15);
  }
}

function drawPanel(data, state, px) {
  blit(px, data.cockpit, 0, TOP, -1);
  const fill = [state.throttle === undefined ? 1 : state.throttle, state.fuel === undefined ? 1 : state.fuel];
  GAUGES.forEach((g, n) => {
    for (let i = 0; i < segments(fill[n]); i++) g.rows.forEach((colour, r) => setPixel(px, 67 + 2 * i, g.y + r, colour(i)));
  });
  const away = outsideZone(state.x, state.z), message = away ? data.text.outside : (state.combat && state.combat.message) || state.message;
  if ((state.combat && state.combat.threat !== undefined ? state.combat.threat : state.threat !== false) && !away) light(px, LAMPS.threat);
  for (const name of ['stall', 'gear', 'flaps', 'brakes', 'auto']) {
    const v = state.lamps && state.lamps[name]; // gear and flaps: 6 strained, 7 broken, as the original colours them
    if (v) light(px, LAMPS[name], v === 6 ? AMBER : v === 7 ? RED : GREEN);
  }
  const combat0 = state.combat, damage = (combat0 && combat0.damage) || 0;
  // Red for a system that is out, amber for one that was hit (the high byte of the damage word).
  for (const [bit, box] of WARNINGS) {
    if (damage & (bit | (bit << 8))) {
      light(px, box, damage & bit ? RED : AMBER);
      glow(px, box);
    }
  }
  if (combat0 && combat0.fireLamps) drawFire(px, data.font, combat0.fireLamps, combat0.clock || 0);
  // FUE follows the fuel left (F2FC): amber under 2000, red under 500.
  // With a burning plane leaking fuel, FUE blinks in turn with the FIRE lamps.
  const leaking = !!(combat0 && combat0.fireLamps && damage & 0x20);
  if (leaking) {
    if (Math.floor((combat0.clock || 0) / BLINK_TICKS) % 2 === 1) { light(px, FUE, RED); glow(px, FUE); }
  } else if (state.fuelLeft !== undefined && state.fuelLeft < 2000) { light(px, FUE, state.fuelLeft < 500 ? RED : AMBER); glow(px, FUE); }
  // Centred in the message window, as the original places its messages.
  if (message) drawText(px, data.font, message, 158 - 2 * message.length, 135, GREEN);
  // Radar page (rows 206.. of the screen pictures) with its range.
  blit(px, data.screens, 32, 144, 0, null, [206, 54]);
  const combat = state.combat;
  if (combat && combat.arm) lightArm(px);
  if (combat && !away) drawContacts(state, px);
  drawText(px, data.font, String((combat ? combat.range : state.range) || 20), 36, 191, RED);
  // Weapons page.
  blit(px, data.screens, 128, 146, 0, null, [0, 54]);
  drawText(px, data.font, combat ? data.names.panel[combat.weapon] : state.weapon || 'CANNON', 128, 147, RED);
  STATIONS.forEach(([x, y], i) => drawText(px, data.font, String((state.stations || [])[i] || 0), x, y, RED));
  drawText(px, data.font, String(combat ? combat.cannon : state.ammo === undefined ? 1760 : state.ammo).padStart(5, '0'), 152, 178, RED);
  drawText(px, data.font, String(combat ? combat.chaff : state.chaff === undefined ? 9 : state.chaff), 152, 190, RED);
  drawText(px, data.font, String(combat ? combat.flare : state.flare === undefined ? 9 : state.flare), 168, 190, RED);
  drawMap(data, state, px);
  if (combat && combat.broken) drawBroken(px, combat.broken, combat.clock);
  // Ejection armed: the three displays go black, with EJECT blinking on each. The word is in the
  // game's pictures.
  if (state.ejectArmed) {
    const lit = Math.floor(((state.combat && state.combat.clock) || 0) / BLINK_TICKS) % 2 === 1;
    for (const [, left] of BROKEN) {
      for (let row = 146; row < 198; row++) px.fill(0, row * 320 + left, row * 320 + left + 64);
      if (lit) blit(px, data.eject, left, 168, 0);
    }
  }
}
if (typeof module !== 'undefined') module.exports = { drawPanel, drawContacts, mapOffset, segments };
