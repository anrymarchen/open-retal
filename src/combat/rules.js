'use strict';
// The original's weapon arithmetic (docs/combat.md), checked against recordings of the running
// game by emulator/check-combat.js. No DOM, files, timers or randomness. Tables come from the
// player's own X.EXE.
(function () {
  const s16 = (v) => (v << 16) >> 16;
  const add32 = (a, b) => (a + b) | 0;
  // The constants of each rule; the check changes them to prove that it would notice.
  const K = { cone: 0x200, rateMax: 0x0aff, pitchShift: 3, bankShift: 3, leanShift: 4, speedShift: 16, cannonShift: 3, carry: 0xffff };

  // exe: the whole X.EXE as bytes.
  function loadTables(exe) {
    const img = exe.subarray(512);
    const word = (o) => img[o] | (img[o + 1] << 8);
    const find = (pattern) => {
      const b = pattern.split(' ').map((h) => (h === '??' ? -1 : parseInt(h, 16)));
      for (let i = 0; i + b.length <= img.length; i++) if (b.every((v, k) => v < 0 || img[i + k] === v)) return i;
      throw new Error('combat table not found in X.EXE: ' + pattern);
    };
    const operand = (pattern, skip) => word(find(pattern) + skip);
    const words = (from, n) => Array.from({ length: n }, (_, i) => word(from + 2 * i));
    const signed = (from, n) => words(from, n).map(s16);
    const classAt = '8a 87 ?? ?? d1 e3 8b 97';
    // Offsets (east, north) of the blasts of the heavy weapons.
    const blasts = (from, n) => Array.from({ length: n }, (_, i) => [s16(word(from + 4 * i)), s16(word(from + 4 * i + 2))]);
    // Explosion sizes: offset of the first frame, bytes a frame, half width, half height.
    const sizes = operand('be ?? ?? 80 fd 09 72', 1);
    const explosions = Array.from({ length: 8 }, (_, i) => {
      const at = sizes + 6 * i;
      return { offset: word(at), step: word(at + 2), w: 2 * img[at + 4], h: 2 * img[at + 5] };
    });
    // The sprites' place in their segment, from the instruction that loads them there.
    const segment = operand('8b f1 8b d3 8e 06 ?? ??', 6);
    const hex = (v) => (v & 0xff).toString(16).padStart(2, '0') + ' ' + (v >> 8).toString(16).padStart(2, '0');
    const sheetAt = operand(`8e 06 ${hex(segment)} ba ?? ??`, 5);
    return {
      sine: signed(operand('8b 85 ?? ?? f7 e9', 2), 1280),
      arctan: { at: 0x80, words: words(operand('bb ?? ?? ba 40 00 3b 07', 1) - 0x80, 0x140) },
      life: words(operand('8b 87 ?? ?? 03 06 ?? ?? 89 46 33', 2), 10),
      speed: signed(operand('8b 9f ?? ?? 0b db 79', 2), 10),
      lockClass: Array.from(img.subarray(operand(classAt, 2), operand(classAt, 2) + 10)),
      range: words(operand(classAt, 8), 10),
      eligible: Array.from(img.subarray(operand('83 fb 69 1a c0 22 87', 7), operand('83 fb 69 1a c0 22 87', 7) + 0x69)),
      blasts: { 0x3ee: blasts(operand('b9 08 00 be ?? ??', 4), 5), 0x3ef: blasts(operand('3d ef 03 74 03 e9 ?? ?? be ?? ??', 9), 7), 0x3f0: blasts(operand('b9 08 00 be ?? ??', 4), 8) },
      explosions: explosions.map((e) => ({ ...e, offset: e.offset - sheetAt })), // bytes into the sprite resource
    };
  }

  const mul = (a, b) => s16((a * b * 2) >> 16); // high word of the doubled product
  const sin = (T, a) => T.sine[(a & 0x7fe) >> 1];
  const cos = (T, a) => T.sine[256 + ((a & 0x7fe) >> 1)];
  // Unit vector (Q15) of a projectile's nose: x east, y down, z north. pitch + is nose down.
  const forward = (T, pitch, heading) => [mul(sin(T, heading), cos(T, pitch)), sin(T, pitch), mul(cos(T, heading), cos(T, pitch))];
  // Direction of a cannon round, from the flight model's angles as sine table offsets.
  const cannonDirection = (T, pitch, heading) => [-mul(sin(T, heading), cos(T, pitch)), -sin(T, pitch), mul(cos(T, heading), cos(T, pitch))];
  const cannonStep = (dt, k = K) => ((dt << 8) >> 1) - ((dt << 8) >> k.cannonShift);

  // Angle of (east, north) in 1/2048 of a circle, by the game's search of its arctangent table.
  function atan2(T, east, north) {
    const octant = (a, b) => { // 0 <= a, b
      if (a === b) return a ? 0x100 : 0;
      const swap = a > b;
      const [small, big] = swap ? [b, a] : [a, b];
      const q = Math.floor((small * 65536) / big) >> 1;
      let i = T.arctan.at, step = 0x40;
      for (;;) {
        i += q >= T.arctan.words[i >> 1] ? step : -step;
        const last = step & 1;
        step >>= 1;
        if (last) break;
      }
      const v = (i - (T.arctan.at - 0x80)) & ~1;
      return swap ? 0x200 - v : v;
    };
    const a = octant(Math.abs(east), Math.abs(north));
    const half = north < 0 ? 0x400 - a : a;
    return (east < 0 ? 0x800 - half : half) & 0x7ff;
  }

  // One guided or straight step of a missile. m: { x, y, z (16.16), pitch, heading, bank,
  // pa, ha, ra, v, speed, target, start, limit }. target: { x, y, z, lead } or null, where
  // lead is added to the position. Returns a new missile.
  function missileStep(T, m, dt, tick, target, k = K) {
    const dt88 = dt << 8;
    const n = { ...m, guided: false };
    if (n.target && s16(m.start - tick) < 0 && target) {
      const lead = target.lead || [0, 0, 0];
      const dx = s16(target.x + lead[0] - (m.x >>> 16)), dy = s16(target.y + lead[1] - (m.y >>> 16)), dz = s16(target.z + lead[2] - (m.z >>> 16));
      const want = wanted(T, dx, dy, dz);
      if (!((want.heading - n.heading - k.cone) & 0x400)) n.target = 0; // 90 degrees off: dropped for good
      else {
        n.guided = true;
        turn(T, n, want, dt, k.leanShift, k);
      }
    }
    return advance(n, m, dt, k);
  }

  // The heading and pitch that point along (dx east, dy down, dz north).
  const wanted = (T, dx, dy, dz) => ({ heading: atan2(T, dx, dz), pitch: atan2(T, dy, Math.max(Math.abs(dx), Math.abs(dz))) });

  // Turns n (a fresh copy) towards the wanted angles: pitch directly, heading by banking.
  // Missiles and aircraft share it; they differ in how fast the bank turns them (leanShift).
  function turn(T, n, want, dt, leanShift, k = K, jink) {
    const eh = (want.heading - n.heading) & 0x7fe, ep = (want.pitch - n.pitch) & 0x7fe;
    const rate = Math.min(dt << 8, k.rateMax);
    // accumulate error * rate into the low word; the high word turns the angle
    const axis = (angle, error, gain, acc) => {
      const product = s16(error << 5) * gain, low = (product & 0xffff) + acc;
      return { acc: low & 0xffff, angle: (angle + (((product >> 16) << 1) & 0xffff) + 1 + (low >> 16)) & 0x7fe };
    };
    const pitch = axis(n.pitch, ep, rate >> k.pitchShift, n.pa);
    n.pitch = pitch.angle; n.pa = pitch.acc;
    const lim = n.limit * 2;
    const rest = 0x7fe - eh;
    let wantBank = rest;
    if (rest >= lim && eh >= lim) {
      wantBank = rest < 0x400 ? lim : (lim ^ 0x7fe);
      if (jink) jink(n);
    }
    let gain = (rate * 3) >> k.bankShift;
    const bankError = s16(wantBank - n.bank);
    if (((bankError + 0x40) & 0xffff) < 0x80) gain >>= 1;
    const bank = axis(n.bank, bankError & 0xffff, gain, n.ra);
    n.bank = bank.angle; n.ra = bank.acc;
    let lean = ~n.bank & 0x07ff;
    if (lean & 0x400) lean |= 0xf800;
    n.ha = (n.ha + ((s16(lean) >> 1) << leanShift)) & 0xffff;
    n.heading = (n.ha >> 5) & 0x7fe;
    n.v = forward(T, n.pitch, n.heading);
  }

  // Moves n one frame on from where m was, along n's nose: speed / 512 units a tick.
  function advance(n, m, dt, k = K) {
    const d = ((dt << 8) * m.speed) >>> k.speedShift;
    n.x = add32(m.x, n.v[0] * d); n.y = add32(m.y, n.v[1] * d); n.z = add32(m.z, n.v[2] * d);
    return n;
  }

  // An aircraft's frame (original 3D55 and 3E45): turn towards a point, then fly.
  // point: [x, y, z] in whole units.
  // jink: called on a hard turn, may change the aircraft's bank limit or speed.
  function steer(T, a, dt, point, leanShift, jink) {
    const n = { ...a };
    turn(T, n, wanted(T, s16(point[0] - (a.x >>> 16)), s16(point[1] - (a.y >>> 16)), s16(point[2] - (a.z >>> 16))), dt, leanShift, K, jink);
    return advance(n, { ...a, speed: n.speed }, dt);
  }

  // The hard turn's chance change (3DAF), from a random word: mostly a new bank limit,
  // sometimes a new speed. level: 1 in the quick mission.
  function jink(a, low, high, level = 1) {
    if (high >= 0x63) return;
    if (low >= 0x2c) { a.limit = low; return; }
    let v = (low * 257) >> 2;
    v += v >> 1;
    v += level < 3 ? 0x600 : 0x700;
    a.speed = (v + a.speed) >> 1;
  }

  // The patrol the original gives an aircraft where it appears (35CF): a diamond of 2048
  // units, two of the points 512 higher.
  const patrol = (x, y, z) => [[x - 1024, y - 512, z], [x, y, z + 1024], [x + 1024, y - 512, z], [x, y, z - 1024]];
  // The original takes the next point when the squared distance is below 2^24 (37AB).
  function reached(a, p) {
    const d = [a.x, a.y, a.z].map((v, i) => s16(p[i] - (v >>> 16)));
    return d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 0x1000000;
  }

  // The swept box test of a projectile against an object, each axis on its own.
  // obj, cur, prev: [x, y, z] in whole units; half: the object's half sizes.
  function crosses(obj, half, cur, prev) {
    const axis = (i) => {
      const H = half[i], a = s16(obj[i] - cur[i]);
      if (a >= 0) return s16(a - H) < 0 || s16(obj[i] - H - prev[i]) < 0;
      return s16(a + H) >= 0 || s16(obj[i] + H - prev[i]) >= 0;
    };
    return axis(1) && axis(2) && axis(0);
  }

  // Damage to an object with hit points `hp`. points: its shape's; wreck: the strength of the
  // shape it turns into, or null when it has none. original: the game's loop, which scores the
  // shape and adds the wreck's strength again until the 16 bit sum carries; else once each.
  // Returns { hp, score, destroyed }.
  function strike(hp, damage, points, wreck, original, k = K) {
    let left = s16(hp - damage);
    if (hp < 0) return { hp, score: 0, destroyed: false };
    if (left > 0) return { hp: left, score: 0, destroyed: false };
    if (wreck === null) return { hp: left, score: points, destroyed: true };
    if (!original) return { hp: wreck, score: points, destroyed: true };
    let score = 0;
    for (let carry = false, turns = 0; !carry && turns < 500; turns++) {
      score += points;
      const rest = left & 0xffff;
      if (wreck < 0) return { hp: wreck, score, destroyed: true };
      carry = wreck + rest > k.carry;
      left = s16(wreck + rest);
    }
    return { hp: left, score, destroyed: true };
  }

  const api = { K, loadTables, mul, forward, cannonDirection, cannonStep, atan2, missileStep, steer, jink, patrol, reached, crosses, strike };
  if (typeof module !== 'undefined') module.exports = api;
  else globalThis.CombatRules = api;
})();
