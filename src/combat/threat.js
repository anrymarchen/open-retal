'use strict';
// The enemy: ground launchers, attacking aircraft, their missiles, what a hit breaks and how
// decoys draw a missile off (docs/combat.md, Ground launchers and Enemy aircraft). The fields it changes: incoming,
// decoys, damage, explosions, scenery, warn, seed. No DOM, files, timers.
(function () {
  const rules = typeof require === 'function' ? require('./rules') : globalThis.CombatRules;
  const s16 = (v) => (v << 16) >> 16;
  const word = (v) => v >>> 16;

  const LAUNCHER = 0x64, FIRST_LAUNCH = 2000, LEVEL = 1, LOW = 75;
  const REACH = (LEVEL + 1) * 1024, HIT_BOX = 40, MISSILE = 9; // its own entry in the life and speed tables
  const WARN_TIME = 200;
  // Damage bits of the original's word FC97.
  const DAMAGE = { cannonOnly: 0x02, noTargetInfo: 0x04, engine: 0x08, fuelLeak: 0x20, fatal: 0x80 };

  const random = (s) => { s.seed = (s.seed * 25173 + 13849) % 65536; return s.seed >> 8; };

  // The first hit breaks little and never fatally (F206); any later one may set any bit.
  function damaged(s) {
    const before = s.damage;
    hit(s);
    // What the damage says on the panel.
    const fresh = s.damage & ~before;
    const said = fresh & DAMAGE.fatal ? 'eject' : fresh & DAMAGE.fuelLeak ? 'structure' : null;
    if (said) { s.warning = said; s.warn = s.clock + WARN_TIME; }
  }

  // The cockpit's three displays: a damaged plane can lose one (4380), 3 chances in 8.
  const DISPLAYS = { radar: 1, weapons: 2, map: 4 };
  function breakDisplay(s) {
    const r = random(s);
    if (r < 0x60) s.broken |= r < 0x20 ? DISPLAYS.map : r < 0x40 ? DISPLAYS.weapons : DISPLAYS.radar;
  }
  // A fire (42CC): with a fuel leak or a fatal hit, explosions on the plane at random intervals,
  // half as far apart with both. A leak that has burnt BURN_TIME after the first damage puts
  // every system out, the HUD too (that one as the owner remembers it), and from then on each
  // explosion may take another display.
  const BURN_TIME = 0x600;
  function burn(s, plane, explode) {
    if (!(s.damage & 0xff)) { s.fireAt = s.clock + BURN_TIME; s.blastAt = s.clock; return; }
    const fire = s.damage & (DAMAGE.fuelLeak | DAMAGE.fatal);
    if (!fire || s.clock < s.blastAt) return;
    if (fire & DAMAGE.fuelLeak && s.clock >= s.fireAt) {
      s.damage |= 0xff;
      s.gutted = true;
      s.fireLamps = 3;
      breakDisplay(s);
    }
    // The FIRE lamps come on one or both (4343), and EJECT, or the damage message, stays up.
    if (!s.fireLamps) s.fireLamps = random(s) & 3;
    s.warning = fire & DAMAGE.fatal ? 'eject' : 'structure';
    s.warn = s.clock + WARN_TIME;
    const wait = (random(s) & 0x38) + 10;
    s.blastAt = s.clock + (fire === (DAMAGE.fuelLeak | DAMAGE.fatal) ? wait : wait * 2);
    explode(s, plane);
  }

  function hit(s) {
    const a = random(s), b = random(s);
    // The low byte puts systems out, the high byte only marks them hit (F1F4-F21E): the first
    // hit puts out few, every hit marks several, so a damaged plane always shows warnings.
    if (s.damage) breakDisplay(s); // F219
    s.damage |= (s.damage ? a : a & b & 0x7e) | (b << 8);
  }

  // An attack (377D, 3823): how near (the high word of the squared distance, ECM and stealth
  // off), the headings and speeds it flies, and the two missiles it has at level 1.
  const NEAR = 0xe4, TOO_NEAR = 4, NOT_BEFORE = 200, IR_FROM = 0x10, IR_SPAN = 0x52, CHASE = 0xa0;
  const SLOWEST = 0xc00, FASTEST = 0x1500, AIRCRAFT_MISSILES = LEVEL + 1;
  // The missiles by their seeker: the weapon whose shape they have, and the decoy that fools them.
  const SEEKERS = { radar: { shape: 1, decoy: 'chaff' }, infrared: { shape: 3, decoy: 'flare' } };

  function missile(T, s, from, pitch, heading, bank, seeker) {
    s.incoming = [...s.incoming, {
      x: from.x, y: from.y, z: from.z, pitch, heading, bank, pa: 0, ha: (heading << 5) & 0xffff, ra: 0,
      v: rules.forward(T, pitch, heading), speed: Math.abs(T.speed[MISSILE]), limit: 0xff, target: 1, decoy: null, aim: null,
      expiry: s.clock + T.life[MISSILE], start: s.clock, seeker,
    }];
    s.warn = s.clock + WARN_TIME;
    s.warning = seeker === 'infrared' ? 'infrared' : 'radar'; // which message (classic/text.js)
  }

  // One frame of an aircraft that attacks or may start to. player: { x, y, z (16.16), speed,
  // outside }; beat: the one frame in 64 ticks on which an attack may start; jink: the hard
  // turn's chance change. Returns the aircraft, and whether it still has to fly its patrol.
  function attack(T, s, a, player, dt, beat, jink) {
    const at = [word(player.x), word(player.y), word(player.z)];
    const off = [a.x, a.y, a.z].map((v, i) => s16(at[i] - word(v)));
    const d = Math.floor((off[0] * off[0] + off[1] * off[1] + off[2] * off[2]) / 65536);
    const patrol = (n) => ({ a: { ...n, attacking: false, firing: false }, patrol: true });
    const stay = (n) => ({ a: n, patrol: false });
    if (!a.attacking) {
      if (d >= NEAR || d < TOO_NEAR || s.clock < NOT_BEFORE || !beat) return { a, patrol: true };
      a = { ...a, attacking: true, firing: false };
      s.warn = s.clock + WARN_TIME;
      s.warning = 'closing';
    }
    if (a.firing) {
      if (a.left > 0) {
        missile(T, s, a, a.pitch, a.heading, a.bank, a.infrared ? 'infrared' : 'radar');
        return patrol({ ...a, left: a.left - 1 });
      }
      return patrol(a);
    }
    if (d === 0) return patrol(a);
    const span = (d - IR_FROM) & 0xffff;
    const error = Math.abs((rules.atan2(T, off[0], off[2]) & 0x7ff) - a.heading);
    const n = { ...rules.steer(T, a, dt, at, 0, jink), infrared: span < IR_SPAN };
    const speed = (target) => {
      const v = Math.min(FASTEST, Math.max(SLOWEST, target));
      return v < n.speed ? v + 4 * dt : v - 4 * dt;
    };
    if (span >= CHASE || player.outside) return s16(n.y >>> 16) < -256 ? stay({ ...n, speed: speed(0x6300) }) : patrol(n);
    if (error >= 0x7e) return stay({ ...n, speed: speed(0x6300) });
    if (s16(n.y >>> 16) >= -128) return patrol(n);
    if (error >= 0x54) return stay(n);
    return stay({ ...n, speed: speed(player.speed + 0x10), firing: error <= 1 });
  }

  // The THREAT lamp. The original's own rule is not found yet: here it is a missile on its way,
  // or an aircraft or SAM launcher near enough to attack.
  function threatened(s, plane, units) {
    if (s.incoming.length) return true;
    const px = word(plane.x), py = word(plane.y), pz = word(plane.z);
    const near = (a) => [a.x, a.y, a.z].reduce((sum, v, i) => sum + s16([px, py, pz][i] - word(v)) ** 2, 0) / 65536 < NEAR;
    return s.aircraft.some((a) => !a.gone && !a.falling && near(a))
      || units.some((u) => u.code === LAUNCHER && !u.gone && Math.abs(s16(u.x - px)) <= REACH && Math.abs(s16(u.z - pz)) <= REACH);
  }

  // At most one launch a frame: the launcher itself leaves the ground as the missile.
  function launch(T, s, plane, units) {
    if (s.clock < FIRST_LAUNCH || -(plane.y >> 16) <= LOW) return null;
    const px = word(plane.x), py = word(plane.y), pz = word(plane.z);
    const unit = units.find((u) => u.code === LAUNCHER && !u.gone && Math.abs(s16(u.x - px)) <= REACH && Math.abs(s16(u.z - pz)) <= REACH);
    if (!unit) return null;
    const dx = s16(px - unit.x), dy = s16(py - unit.y), dz = s16(pz - unit.z);
    const heading = rules.atan2(T, dx, dz) & 0x7fe, pitch = rules.atan2(T, dy, Math.max(Math.abs(dx), Math.abs(dz))) & 0x7fe;
    missile(T, s, { x: unit.x << 16, y: s16(unit.y) << 16, z: unit.z << 16 }, pitch, heading, 0, null);
    return unit;
  }

  // plane: its record as core.js planeOf gives it. explode(s, position): an explosion there.
  function fly(T, s, plane, dt, explode) {
    s.incoming = s.incoming.filter((m) => s.clock - m.expiry <= 0).map((m) => {
      // A missile drawn off follows its decoy, and then the spot where the decoy was last.
      const d = m.decoy !== null && s.decoys.find((v) => v.id === m.decoy);
      const at = m.decoy === null ? plane : d || m.aim;
      const target = { x: word(at.x), y: word(at.y), z: word(at.z), lead: m.decoy === null ? plane.v.map((v) => v >> 8) : undefined };
      const n = rules.missileStep(T, m, dt, s.clock, target);
      n.prev = [word(m.x), word(m.y), word(m.z)];
      if (d) n.aim = { x: d.x, y: d.y, z: d.z };
      return n;
    }).filter((n) => {
      // Outside the war zone the plane cannot be hit (F1C6).
      if (!plane.outside && rules.crosses([word(plane.x), word(plane.y), word(plane.z)], [HIT_BOX, HIT_BOX, HIT_BOX], [word(n.x), word(n.y), word(n.z)], n.prev)) {
        explode(s, plane);
        damaged(s);
        return false;
      }
      if (n.y < 0) return true;
      explode(s, { x: n.x, y: 0, z: n.z });
      return false;
    });
  }

  // A new decoy draws off the first missile still after the plane that it can fool: chaff a
  // radar missile, a flare an infrared one, either a launcher's.
  function decoyed(s, decoy) {
    const i = s.incoming.findIndex((m) => m.decoy === null && m.target && (!m.seeker || SEEKERS[m.seeker].decoy === decoy.kind));
    if (i >= 0) s.incoming = s.incoming.map((m, n) => (n === i ? { ...m, decoy: decoy.id, aim: { x: decoy.x, y: decoy.y, z: decoy.z } } : m));
  }

  const api = { DAMAGE, DISPLAYS, threatened, burn, SEEKERS, AIRCRAFT_MISSILES, attack, launch, fly, decoyed, damaged };
  if (typeof module !== 'undefined') module.exports = api;
  else globalThis.Threat = api;
})();
