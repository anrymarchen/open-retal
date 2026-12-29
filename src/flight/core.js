'use strict';
// The original's flight arithmetic (docs/flight.md), verified against recordings
// by emulator/check-flight.js. No DOM, files, timers or randomness. State values
// are the game's raw units. Lookup tables come from the player's own X.EXE.
(function () {
  const s16 = (v) => (v << 16) >> 16, u16 = (v) => v & 0xffff, s8 = (v) => (v << 24) >> 24;
  const div = (a, b) => Math.trunc(a / b);
  const angle = (a) => ((a >> 6) & 0x3ff) * 2;                  // 16-bit angle -> byte offset in the sine table
  const odd = (v) => ((v >> 7) ^ (v >> 6)) & 1;                 // bits 6 and 7 of a high byte differ

  // exe: the whole X.EXE as bytes.
  function loadTables(exe) {
    const img = exe.subarray(512);
    const word = (o) => img[o] | (img[o + 1] << 8);
    const operand = (pattern, skip) => {
      const b = pattern.split(' ').map((h) => (h === '??' ? -1 : parseInt(h, 16)));
      for (let i = 0; i + b.length <= img.length; i++) {
        if (b.every((v, k) => v < 0 || img[i + k] === v)) return word(i + skip);
      }
      throw new Error('flight table not found in X.EXE: ' + pattern);
    };
    const bytes = (from, n) => Array.from(img.subarray(from, from + n));
    const sine = operand('8b 85 ?? ?? f7 e9', 2);
    const runways = operand('be ?? ?? 03 f0 ad', 1);
    return {
      sine: Array.from({ length: 1280 }, (_, i) => s16(word(sine + 2 * i))),
      limit: bytes(operand('bb ?? ?? d7 8a c8', 1), 80),        // 8 rows x 10, max g in tenths
      ref: bytes(operand('8a 87 ?? ?? 8a e7 75', 2), 72),       // 9 rows x 8, stall reference speed
      ceil: bytes(operand('8a 87 ?? ?? 8a e7 d1 e0', 2), 72),   // 9 rows x 8, speed ceiling
      runways: [0, 1, 2, 3].map((t) => [0, 1, 2, 3, 4].map((r) => ({ x: word(runways + 20 * t + 4 * r), z: word(runways + 20 * t + 4 * r + 2) }))),
    };
  }

  // Keyboard: two key bits per axis -> -full, 0, +full, or half in the current direction.
  function axes(keys) {
    let al = keys & 0x94;
    al = ((al << 1) | (al >> 7)) & 0xff;
    let ax = u16(al | (keys & 0xff00));
    ax = u16((ax << 1) | (ax >> 15));
    al = ax & 0xff;
    let t = al + 0xc0; al = ((t << 1) | (t >> 8)) & 0x3f;
    t = al + 0xe0; al = ((t << 1) | (t >> 8)) & 0xff;
    const ror2 = (v) => ((v >> 2) | (v << 6)) & 0xff;
    al = ror2(al); const roll = al >> 6;
    al = ror2(al); const pitch = al >> 6;
    return { roll, pitch };
  }
  // full is negative for pitch: the same key bits mean the opposite sign there.
  function command(code, full, previous) {
    if (code === 1) return -full;
    if (code === 2) return full;
    if (code === 3) return previous < 0 ? -(Math.abs(full) >> 1) : Math.abs(full) >> 1;
    return 0;
  }
  // Keys to roll and pitch commands. `keys` is the game's key word, KEY below.
  function input(s, dt88, keys, shift) {
    const a = axes(keys);
    const one = (code, full, last, target, slew) => {
      const raw = command(code, full, last);
      const mean = ((raw - s16(target)) >> 1) + s16(target);    // half-way to the new target
      const step_ = mean ? dt88 >> 1 : dt88;                    // slew: half speed away from zero
      const from = s16(slew);
      const value = from <= mean ? Math.min(from + step_, mean) : Math.max(from - step_, mean);
      return { raw, value, out: (dt88 * value) >> 16 };
    };
    const r = one(a.roll, shift ? 0x2600 : 0x1300, s16(s.rollCmd), s.rollTarget, s.rollSlew);
    const p = one(a.pitch, shift ? -0x1800 : -0x1000, s16(s.pitchCmd), s.pitchTarget, s.pitchSlew);
    const dead = s.state === 12 || (s.flags & 8);
    return {
      rollTarget: u16(r.raw), rollSlew: u16(r.value), rollCmd: u16(dead ? 0 : r.out),
      pitchTarget: u16(p.raw), pitchSlew: u16(p.value), pitchCmd: u16(dead ? 0 : div(p.out * 32768, dt88)),
    };
  }
  const KEY = { right: 4, left: 16, up: 128, down: 32768 };     // arrows; down pulls up

  // One frame of the flight step. p: state after the previous frame (not changed).
  // frame: { dt, keys, shift, before(s), after(s), turnRate }. before/after apply
  // key events on either side of the step. turnRate: undefined = as the original,
  // bank turns once per frame; a number = that many reference frames a second.
  function step(tables, p, frame) {
    const sin = (off) => tables.sine[off >> 1], cos = (off) => tables.sine[256 + (off >> 1)];
    const { dt, turnRate } = frame, s = { ...p }, dt88 = dt << 8;
    Object.assign(s, input(p, dt88, frame.keys, frame.shift));
    if (frame.before) frame.before(s);

    // overspeed damage to flaps (low byte) and gear (high byte)
    let lo = s.devices & 3, hi = (s.devices >> 8) & 3;
    if (lo & 2) { if (p.speed >= 0x820) lo |= 4; if (p.speed >= 0xb68) lo = 7; }
    if (hi & 2) { if (p.speed >= 0x790) hi |= 4; if (p.speed >= 0xa28) hi = 7; }
    s.devices = lo | (hi << 8);
    if (s.auto & 2) {                                           // throttle ramp to full (Z)
      const t = s.throttle + 4 * dt;
      if (t < 500) s.throttle = t; else { s.throttle = 500; s.auto &= ~2; }
    }
    // autopilot speed hold: the speed brake opens above the speed it was switched on at
    if ((p.options & 0x40) && (s.pilot & 2) && p.alt > 20) s.modes = (s.modes & ~2) | (p.speed >= s.autoSpeed ? 2 : 0);
    if (s.auto & 0x20) {                                        // self levelling
      const toward0 = (v, by) => { const m = Math.max(Math.abs(s16(v)) - by, 0); return u16(s16(v) < 0 ? -m : m); };
      s.pitch = toward0(s.pitch, 32 * dt);
      if (!s.pitch) { s.bank = toward0(s.bank, 128 * dt); if (!s.bank) s.auto &= ~0x20; }
    }
    // fuel
    let empty = !!(s.engine & 8);
    if (!empty) {
      let f = s.fuel * 65536 + s.fuelLo - s.throttle * 16 * dt;
      const borrow = f < 0; if (borrow) f += 4294967296;
      s.fuel = Math.floor(f / 65536); s.fuelLo = f % 65536;
      if (borrow || s.fuel === 0) { s.fuel = 0; empty = true; }
    }
    if (empty) s.throttle = Math.max(s.throttle - (dt >> 1), 0);

    // pitch rate
    const bankOff = angle(s.bank);
    let cmd = s16(s.pitchCmd);
    if ((((bankOff >> 8) + 1) & 2) && !odd(((s.pitch >> 8) & 0x60) << 1)) cmd >>= 2;
    const prod = cmd * cos(bankOff);
    let top = Math.floor(prod / 65536), v = prod;
    if (top >= 0x1000) v = 0x10000000; else if (top < -0x1000) v = -0x10000000;
    const rate = div(Math.floor(v / 2), 4 * Math.max(s16(p.speed), 2000));

    // load factor
    const altHi = p.alt >> 8, spd = p.speed >> 9;
    const limit = spd >= 10 ? 15 : tables.limit[((altHi & 0x38) >> 3) * 10 + spd];
    let want = gTarget(cos(bankOff), s.pitchCmd, limit);
    if (p.alt <= 20 && p.speed < 0x230) want = 10;
    const g = s8(p.g), far = Math.abs(s8((want - g) & 0xff));
    s.g = u16(far <= dt ? want : s8((want - g) & 0xff) < 0 ? g - dt : g + dt) & 0xff;

    // pitch, with the flip over the vertical
    let pitch = u16(s.pitch + Math.floor((rate * dt88 * 8) / 65536));
    let heading = s.heading, bank = s.bank;
    if (odd(pitch >> 8)) { heading = u16(heading + 0x8000); bank = u16(bank + 0x8000); pitch = u16(~pitch) ^ 0x8000; }
    s.pitch = groundPitch(pitch, p.alt, p.speed, dt88);
    const pitchOff = angle(s.pitch);

    // heading: the bank part is per frame, the pull part is scaled by time
    let lean = bank;
    if (odd(lean >> 8)) lean = u16(-lean) ^ 0x8000;
    let turn = (s16(lean) * cos(pitchOff)) >> 21;
    if (turnRate !== undefined) {                               // hundredths of a unit are carried over
      const t = (p.turnCarry || 0) + turn * turnRate * dt;
      turn = Math.floor(t / 100);
      s.turnCarry = t - turn * 100;
    }
    heading = u16(heading + turn);
    if (!(((pitchOff >> 8) ^ (pitchOff >> 9)) & 1)) {
      let q = s16(s.pitchCmd) * sin(bankOff);
      const h = Math.floor(q / 65536);
      if (h >= 0x1000) q = 0x0fff * 65536 + 0xff00 + (q & 0xff); else if (h < -0x1000) q = -0x10000000 + (q & 0xff);
      heading = u16(heading + ((s16(u16(Math.floor((q * 8) / 65536))) * dt88) >> 16));
    }

    // stall reference, speed ceiling, sink or surplus, departure
    s.flags &= ~8;
    const load = Math.max(Math.abs(s8(s.g)) - 5, 0);
    let row = (altHi << 1) & 0xff; if (row >= 0x48) row = 0x40;
    const index = (row & 0x78) | Math.min(div(load, 10), 7);
    const flapsOut = ((s.devices ^ 2) & 3) === 0;
    const ref = u16((tables.ref[index] - (flapsOut ? 23 : 0)) << 5);
    s.ceiling = tables.ceil[index] << 5;
    const k = s8(u16((s8(u16(cos(pitchOff)) >> 8) * s8(u16(cos(bankOff)) >> 8)) << 1) >> 8);
    let lift;
    if (p.speed >= ref) lift = u16(s8(u16((p.speed - ref) << 2) >> 8) * k - 0x0c00);
    else if (p.speed - ref + (ref >> 2) >= 0) {
      const q = Math.floor(((p.speed - ref + (ref >> 2)) * 65536) / ref);
      lift = u16((q >> 3) + (q >> 4) - 0x0c00);
    } else {                                                    // departure: nose drops
      let a = u16(s.pitch - (dt88 >> 2));
      if (s16(a) <= s16(0xc001)) { heading = u16(heading + bank); bank = 0; a = 0xc001; }
      s.pitch = groundPitch(a, p.alt, p.speed, dt88);
      s.flags |= 8;
      lift = u16(-0x0c00);
    }

    // position: speed*dt/512 units of distance per frame
    const along = (dt88 * s16(p.speed)) >> 16;
    let y = p.alt * 65536 + p.altFrac + s16(lift) * (dt88 >> 4) + sin(pitchOff) * along;
    let alt = Math.floor(y / 65536), frac = y - alt * 65536;
    if (s16(u16(alt)) <= 20) { alt = 20; frac = 0; s.flags &= ~8; }
    else if (u16(alt) >> 8 >= 0x40) { alt = 0x3fff; frac = 0xffff; }
    s.alt = u16(alt); s.altFrac = frac;
    const hdg = angle(heading), flat = (cos(pitchOff) * along * 2) >> 16;
    const move = (ext, hiw, low, d) => {
      let t = (s8(ext) * 65536 + hiw) * 65536 + low + d;
      const e = Math.floor(t / 4294967296); t -= e * 4294967296;
      return [e & 0xff, Math.floor(t / 65536), t % 65536];
    };
    [s.xExt, s.x, s.xLo] = move(p.xExt, p.x, p.xLo, flat * s16(u16(-sin(hdg))));
    [s.zExt, s.z, s.zLo] = move(p.zExt, p.z, p.zLo, flat * cos(hdg));

    // roll
    let roll = Math.max(-dt88, Math.min(dt88, s16(s.rollCmd)));
    if (s.alt <= 20) { if (p.speed >> 8) heading = u16(heading + roll); roll = 0; }  // nosewheel above 32 kt
    s.bank = u16(bank + roll * 8);
    s.heading = heading;

    // airspeed: thrust against drag
    const d = ((63 - (s.alt >> 8)) & 0xff) + ((((p.speed >= 0x1220 ? p.speed + 0x50 : p.speed) >> 1) * 6 >> 8) & 0xff);
    let a = div(Math.max(s.throttle - 135, 0) * 8, Math.max(Math.abs(s8(s.g)), 10));
    a -= 2 * s8(u16(sin(pitchOff)) >> 8);
    a -= d + (d >> 2);
    if (s.alt <= 20) a -= 50;
    if (s.modes & 2) a -= 153;
    if (flapsOut) a -= 15;
    let sp = u16(p.speed) * 65536 + p.speedFrac + s16(u16(a << 2)) * dt88 * 2;
    sp = ((sp % 4294967296) + 4294967296) % 4294967296;
    let speed = Math.floor(sp / 65536);
    s.speedFrac = sp % 65536;
    if (speed >> 8 >= 0x20) speed = s8(speed >> 8) >= 0x20 ? 0x1fff : 0;
    if (s16(speed) > s16(s.ceiling)) speed = Math.max(speed - 6 * dt, s.ceiling);
    s.speed = u16(speed);

    if (s.alt <= 20) { s.groundBank = s.bank; s.bank = 0; }     // the ground test squares the wings
    if (frame.after) frame.after(s);
    return s;
  }

  function gTarget(c, cmd, limit) {
    let a = s16(cmd) >> 1;
    a = Math.max(-0x2cff, Math.min(0x2cff, a));
    const cu = u16(c);
    let hold = 0x63;                                            // 10 sec(bank) - 10 + 10 cos(bank)
    if (cu >= 10 && cu <= 0xfff6) {
      const q = Math.abs(div(0x4ffff, c));
      if (q < 100) hold = (0xf6 + q + (u16(20 * s8(cu >> 8) + 0x80) >> 8)) & 0xff;
    }
    let al = s8(hold);
    if (limit < al) al = s8(((al + limit) & 0xff) >> 1);        // over the envelope: average with it
    const demand = s8(div(a, 90));
    const sum = al + demand;
    if (sum > 127 || sum < -128) return (al & 0xff) + (demand & 0xff) > 0xff ? -30 : 90;
    return Math.max(-30, Math.min(90, sum));
  }

  function groundPitch(value, alt, speed, dt88) {
    if (alt > 20) return value;
    let a = value;
    if (a & 0x8000) a = Math.min(a + (dt88 >> 2), 0x10000) & 0xffff;
    else a = Math.max(a - (dt88 >> 4), 0);
    let up = u16(speed << 1);
    if (up >> 8 >= 8) up = 0x7ff;
    if (a < up) return a;
    if (s16(a) > s16(up)) return up;
    if (up >> 8 >= 1) up = 0x100;
    const down = s16(-up);
    return s16(a) >= down ? a : u16(down);
  }

  // ---- A whole flight: states, key events, ground test ----------------------

  const LANDED = 0x10, RAMP = 2, LEVEL = 0x20;
  // Fuel (the high word of the counter): the quick mission read about 8340 just
  // after its start. The F bar read 9 of 10 at 7536, so its full scale is near 8192.
  const FUEL_START = 8340, FUEL_FULL = 8192;
  const CRASHED = 7, DAMAGED = 15;

  function blank() {
    return {
      theatre: 2, speed: 0, speedFrac: 0, bank: 0, pitch: 0, heading: 0x8000, g: 10, alt: 20, altFrac: 0,
      x: 0, xLo: 0, xExt: 0, z: 0, zLo: 0, zExt: 0, rollCmd: 0, pitchCmd: 0, rollTarget: 0, pitchTarget: 0,
      rollSlew: 0, pitchSlew: 0, throttle: 300, fuel: FUEL_START, fuelLo: 0, ceiling: 0x1fff, devices: 0, modes: 0,
      auto: 1, pilot: 0, autoSpeed: 0, options: 0, engine: 0, state: 0, flags: 0, tick: 0, turnCarry: 0,
      ending: 0, reason: null,
    };
  }

  // Key events: 'gear', 'flaps', 'brake', 'full', 'autopilot', 'level', or a
  // number of throttle units to add.
  function apply(s, e) {
    if (typeof e === 'number') { s.throttle = Math.max(0, Math.min(500, s.throttle + e)); s.auto &= ~RAMP; }
    else if (e === 'gear') { if (s.alt > 20 && !(s.devices & 0x0100)) s.devices ^= 0x0200; }
    else if (e === 'flaps') { if (!(s.devices & 1)) s.devices ^= 2; }
    else if (e === 'brake') s.modes ^= 2;
    else if (e === 'full') s.auto |= RAMP;
    else if (e === 'level') s.auto |= LEVEL;
    else if (e === 'autopilot') {
      if (s.pilot & 2) { s.pilot &= ~2; s.modes &= ~2; s.auto &= ~LEVEL; }
      else { s.pilot |= 2; s.auto |= LEVEL; s.autoSpeed = s.speed; }
    }
  }

  // Angle limits are in 2048ths of a circle. Run every frame the plane is on the ground. Returns why the mission ends, or null.
  function groundTest(tables, s, touchdown) {
    const near = (v, r) => s16(u16(v - r));
    const on = tables.runways[s.theatre].some((r) => {
      const dx = near(s.x, r.x), dz = near(s.z, r.z);
      return Math.abs(dx) <= 150 && dz >= -2550 && dz <= 50;
    });
    if (!on) return 'runway';
    if (Math.abs(s16(s.groundBank)) >> 5 > 28) return 'bank';
    if (Math.abs(s16(s.pitch)) >> 5 > Math.min(s.speed, 880) >> 4) return 'pitch';
    if (touchdown && s.speed < 40) return 'slow';
    if (((s.devices >> 8) & 3) !== 2) return 'gear';
    if ((s.modes & 2) && s.throttle >= 350) return 'brake';
    if (s.speed > 2608) return 'overspeed';
    return null;
  }

  function createCore(tables, { turnRate } = {}) {
    // 'air': as the quick mission starts. 'runway': stopped, gear down and flaps up, on a theatre's first runway.
    function start(where = 'air', theatre = 2) {
      const s = { ...blank(), theatre };
      if (where === 'runway') {
        const r = tables.runways[theatre][0];
        return { ...s, x: r.x, z: u16(r.z - 100), xExt: s16(r.x) < 0 ? 255 : 0, zExt: s16(u16(r.z - 100)) < 0 ? 255 : 0, throttle: 135, devices: 0x0200, modes: s.modes | 2, auto: 1 | LANDED }; // brakes on
      }
      return { ...s, alt: 3000, z: u16(-2533), zExt: 255, speed: 3200, autoSpeed: 3200, throttle: 500 };
    }
    // One frame of `ticks` hundredths of a second (at most 25, as the original).
    // controls: { left, right, up, down, shift: held; events: [...] }.
    function advance(state, controls = {}, ticks = 2) {
      if (state.ending) return { ...state };
      const dt = Math.max(1, Math.min(25, Math.round(ticks)));
      let keys = 0;
      for (const [name, bit] of Object.entries(KEY)) if (controls[name]) keys |= bit;
      const s = step(tables, state, {
        dt, keys, shift: controls.shift ? 4 : 0, turnRate,
        before: (n) => { for (const e of controls.events || []) apply(n, e); },
      });
      s.tick = state.tick + dt;
      s.options = (s.tick >> 6) !== (state.tick >> 6) ? 0x40 : 0;  // speed hold decides every 64 ticks
      if (s.alt <= 20) {
        s.reason = groundTest(tables, s, !(state.auto & LANDED));
        if (s.reason) s.ending = s.reason === 'brake' || s.reason === 'overspeed' ? DAMAGED : CRASHED;
        else s.auto |= LANDED;
      } else s.auto &= ~LANDED;
      return s;
    }
    return { start, advance };
  }

  // A state in the units the classic renderer takes: map units, degrees, knots.
  // The renderer's bank is positive to the right, the game's to the left.
  function pose(s) {
    // Past the edge of the map the position goes on in an overflow byte.
    const whole = (ext, v) => s8(ext) * 65536 + u16(v);
    const deg = (a) => (s16(a) * 360) / 65536;
    return {
      theatre: s.theatre,
      x: whole(s.xExt, s.x) + s.xLo / 65536, z: whole(s.zExt, s.z) + s.zLo / 65536, altitude: s.alt + s.altFrac / 65536,
      heading: (360 - (s.heading * 360) / 65536) % 360, pitch: deg(s.pitch), bank: -deg(s.bank),
      speed: s.speed >> 3, g: s8(s.g) / 10, throttle: s.throttle / 500, fuel: Math.min(1, s.fuel / FUEL_FULL), fuelLeft: s.fuel,
      lamps: {
        stall: !!(s.flags & 8), gear: s.devices >> 8 & 7, flaps: s.devices & 7, // 0 up, 2 down, 6 strained, 7 broken
        brakes: !!(s.modes & 2), auto: !!(s.pilot & 2),
      },
    };
  }

  const api = { loadTables, createCore, step, input, pose, KEY, FUEL_START };
  if (typeof module !== 'undefined') module.exports = api;
  else globalThis.Flight = api;
})();
