'use strict';
// Weapons, projectiles, decoys, explosions, the lock, damaged scenery and the enemy
// aircraft (docs/combat.md).
// State in, new state out; the input is not changed. No DOM, files, timers or randomness.
// The aircraft fly their patrols and attack (threat.js).
(function () {
  const rules = typeof require === 'function' ? require('./rules') : globalThis.CombatRules;
  const threat = typeof require === 'function' ? require('./threat') : globalThis.Threat;
  const routes = typeof require === 'function' ? require('./routes') : globalThis.Routes;
  const { outsideZone } = typeof require === 'function' ? require('../classic/range') : globalThis;
  const reachOf = typeof require === 'function' ? require('../classic/range').viewReach : viewReach;
  const s16 = (v) => (v << 16) >> 16;
  // Position with its overflow byte; recordings and tests may not have one.
  const whole = (ext, v) => (ext === undefined ? s16(v) : ((ext << 24) >> 24) * 65536 + (v & 0xffff));
  const word = (v) => v >>> 16; // whole units of a 16.16 position
  const at = (p) => [word(p.x), word(p.y), word(p.z)];

  const CANNON = 9, MAVERICK = 5, MRASM = 7, ROUNDS = 6, MISSILES = 8, POOL = 8;
  const HIT_REACH = 0x400;
  const CANNON_GAP = 18; // ticks between shells: six in a shell's 110 ticks, the most the six slots sustain
  const CANNON_LIFE = 110, DECOY_LIFE = 256, BLAST_LIFE = 63, GUIDE_AFTER = 5;
  const RANGES = [20, 10, 5, 2];
  const LOADS = { stores: 99, cannon: 176, chaff: 9, flare: 9 };
  const HIT = 0, CANNON_HIT = 1; // explosion kinds
  // The lock's box in view space, which is half the world's size: the high words of x and y
  // and of the depth.
  const BOX = { 0: 120, 1: 40 };
  // The original's tick bits that mark a frame as the one in 128 ticks (FC8E bit 7).
  const BEAT = 128, ATTACK_BEAT = 64;
  const AIRCRAFT = 23, AIRCRAFT_SPEED = 4000, SPLASH_TIME = 200;
  const AIR_CODES = [0x52, 0x53, 0x44];

  // Where the aircraft appear. The original's places are not ported: these are our own,
  // the same for every flight, at the heights seen there (600 to 1300 up).
  // at: where a mission group puts its aircraft (file positions), or nothing for the quick mission.
  function squadron(seed, at) {
    let n = seed + 1;
    const next = (span) => { n = (n * 75) % 65537; return Math.floor((n * span) / 65537); };
    return Array.from({ length: at ? at.length : AIRCRAFT }, (_, k) => {
      // In the original a list link overwrites the x of the first patrol point with an
      // address 493 lower for each aircraft. That point is far off, so they fly long legs.
      const far = s16(0x8f7c - 493 * k), spawn = next(60000) - 30000;
      let x = Math.abs(s16(far - spawn)) < 8192 ? s16(spawn + 16384) : spawn, y = -600 - next(700), z = next(60000) - 30000;
      const heading = next(1024) * 2;
      if (at) [x, y, z] = [s16(at[k][0] + 32768), at[k][1], s16(at[k][2] + 32768)];
      return {
        x: x << 16, y: y << 16, z: z << 16, pitch: 0, heading, bank: 0, pa: 0, ha: (heading << 5) & 0xffff, ra: 0,
        v: [0, 0, 0], speed: AIRCRAFT_SPEED, limit: 0xff, route: rules.patrol(x, y, z).map((p, i) => (i ? p : [far, p[1], p[2]])), left: threat.AIRCRAFT_MISSILES, hunted: false, drops: 10, dropped: false, leg: 0, falling: null, gone: false, hp: null,
      };
    });
  }

  // Half the picture's width and height at depth 1 (160/256, 56/256).
  const SEEN = { x: 0.625, y: 0.21875 };

  // data: the shapes and placements of the player's files (classic/load.js):
  // { combat: tables, scenery: [header], wrecks: [header], weapons: [header], theatres }.
  // A header is { code, points, strength, wreck, size }.
  // options.originalScoring: repeat the original's scoring loop. options.counting: count
  // ammunition, which the quick mission does not.
  function createCombat(data, options = {}) {
    const T = data.combat;
    const first = data.scenery.length;
    const shapes = [...data.scenery, ...data.wrecks, ...(data.aircraft ? [data.aircraft] : [])];
    const airShape = shapes.length - 1;
    // A wreck word with bit 15 set names the replacement shape by its code.
    const byCode = new Map(data.wrecks.map((w, i) => [w.code, first + i]));
    const replacement = (shape) => {
      const w = shapes[shape].wreck;
      return w & 0x8000 && byCode.has(w) ? byCode.get(w) : null;
    };
    const damage = data.weapons.map((w) => w.strength);
    const placed = data.theatres.map((t) => t.scenery.map((r) => ({
      shape: r.type, code: data.scenery[r.type].code, x: (r.pos[0] + 32768) & 0xffff, y: r.pos[1] & 0xffff, z: (r.pos[2] + 32768) & 0xffff,
    })));

    function start(theatre = 2) {
      return {
        theatre, clock: 0, weapon: CANNON, stores: Array(9).fill(LOADS.stores), cannon: LOADS.cannon, chaff: LOADS.chaff, flare: LOADS.flare,
        side: 1, rounds: Array(ROUNDS).fill(null), missiles: [], decoys: [], explosions: Array(POOL).fill(null), next: 0,
        scenery: data.theatres.map(() => ({})), // changed objects only: index -> { shape, hp, removed }
        moved: {}, // vehicles on their routes: index -> where each is now
        target: null, near: false, launchReady: false, score: 0, range: 0, gunReady: 0,
        aircraft: data.aircraft ? squadron(theatre, data.aircraftAt).map((a) => ({ ...a, hp: data.aircraft.strength })) : [],
        kills: 0, splash: 0,
        warning: null, crashed: false, last: null, incoming: [], damage: 0, broken: 0, gutted: false, fireLamps: 0, fireAt: 0x600, blastAt: 0, warn: 0, seed: 1, decoyId: 0,
      };
    }

    // Targets are numbered through the scenery and on into the aircraft.
    const count = (s) => placed[s.theatre].length;
    // A thing of the theatre where it is now.
    const here = (s, i) => (s.moved[i] ? { ...placed[s.theatre][i], x: Math.round(s.moved[i].x) & 0xffff, z: Math.round(s.moved[i].z) & 0xffff } : placed[s.theatre][i]);
    // Vehicles drive until they are hit.
    function drive(s, dt) {
      const next = { ...s.moved };
      for (const { i, route, faces } of data.moving || []) {
        const o = placed[s.theatre][i], now = stateOf(s, i);
        if (now.removed || now.shape !== o.shape) continue;
        const n = routes.advance(next[i] || routes.start(o.x, o.z), route, dt);
        next[i] = faces ? { ...n, shape: faces[n.face] } : n;
      }
      s.moved = next;
    }
    function objectAt(s, i) {
      if (i < count(s)) {
        const o = here(s, i), state = stateOf(s, i);
        return { x: o.x, y: state.y === undefined ? o.y : state.y, z: o.z, code: o.code, shape: state.shape, gone: state.removed, wreck: state.shape !== o.shape };
      }
      const a = s.aircraft[i - count(s)];
      return { x: word(a.x), y: word(a.y), z: word(a.z), code: data.aircraft.code, shape: airShape, gone: a.gone || !!a.falling, v: a.v };
    }

    const beat = (s, dt, every = BEAT) => Math.floor(s.clock / every) !== Math.floor((s.clock - dt) / every);
    const random = (s) => { s.seed = (s.seed * 25173 + 13849) % 65536; return s.seed >> 8; };
    function fly(s, dt, player) {
      const hard = beat(s, dt) ? (a) => rules.jink(a, random(s), random(s)) : undefined;
      s.aircraft = s.aircraft.map((a) => {
        if (a.gone) return a;
        if (a.falling) {
          const n = rules.steer(T, a, dt, a.falling, 4);
          if (n.y < 0) return n;
          explode(s, { x: n.x, y: 0, z: n.z }, HIT);
          s.kills++;
          s.splash = s.clock + SPLASH_TIME;
          return { ...n, gone: true };
        }
        if (a.hunted && beat(s, dt)) a = dropDecoy(s, a, s.aircraft.indexOf(a));
        if (player) {
          const hunt = threat.attack(T, s, a, player, dt, beat(s, dt, ATTACK_BEAT), hard);
          if (!hunt.patrol) return hunt.a;
          a = hunt.a;
        }
        const leg = rules.reached(a, a.route[a.leg]) ? (a.leg + 1) % a.route.length : a.leg;
        return rules.steer(T, { ...a, leg }, dt, a.route[leg], 0, hard);
      });
    }

    // Once fired at, an aircraft drops chaff and flares by turns (36BC): one time in four each
    // 128 ticks, ten in all. Its chaff draws off a missile aimed at it; its flare only shows.
    function dropDecoy(s, a, j) {
      if ((random(s) & 7) > 1) return a;
      const chaff = !a.dropped;
      const d = { id: ++s.decoyId, kind: chaff ? 'chaff' : 'flare', x: a.x, y: a.y, z: a.z, expiry: s.clock + DECOY_LIFE };
      s.decoys = [...s.decoys, d];
      if (chaff) {
        const target = count(s) + j, i = s.missiles.findIndex((m) => m.target === target);
        if (i >= 0) s.missiles = s.missiles.map((m, n) => (n === i ? { ...m, lure: d.id, aim: { x: d.x, y: d.y, z: d.z } } : m));
      }
      return { ...a, dropped: chaff, drops: a.drops > 1 ? a.drops - 1 : 10, hunted: a.drops > 1 };
    }

    // A shot-down aircraft dives for the ground ahead of it (3708).
    function fell(a) {
      const ahead = (i, p) => s16(word(p) + ((a.v[i] * a.speed * 2) >> 16));
      return { ...a, hp: 0, falling: [ahead(0, a.x), 2, ahead(2, a.z)] };
    }

    const stateOf = (s, i) => s.scenery[s.theatre][i] || { shape: placed[s.theatre][i].shape, hp: shapes[placed[s.theatre][i].shape].strength, removed: false };
    const loaded = (s, w) => (w === CANNON ? s.cannon > 0 : s.stores[w] > 0);

    // The plane as the game's object record has it: position in 16.16 (y down), and the
    // angles as sine table offsets.
    function planeOf(f) {
      const offset = (a) => ((a >> 6) & 0x3ff) * 2;
      return {
        x: ((f.x << 16) | f.xLo) | 0, y: -(f.alt * 65536 + f.altFrac) | 0, z: ((f.z << 16) | f.zLo) | 0,
        flightPitch: offset(f.pitch), flightHeading: offset(f.heading),
        pitch: ~offset(f.pitch) & 0x7fe, heading: ~offset(f.heading) & 0x7fe, bank: offset(f.bank),
      };
    }

    function explode(s, p, kind) {
      s.explosions[s.next] = { x: p.x, y: p.y, z: p.z, kind, expiry: s.clock + BLAST_LIFE };
      s.next = (s.next + 1) % POOL;
    }
    // Where a projectile of this weapon struck.
    function impact(s, p, weapon, kind) {
      const pattern = T.blasts[0x3e8 + weapon];
      if (!pattern) return explode(s, p, kind);
      for (const [dx, dz] of pattern) explode(s, { x: (p.x + dx * 65536) | 0, y: p.y, z: (p.z + dz * 65536) | 0 }, HIT);
    }

    function move(s, dt, player) {
      fly(s, dt, player);
      const step = rules.cannonStep(dt);
      s.rounds = s.rounds.map((r) => {
        if (!r || s.clock - r.expiry > 0) return null;
        const n = { ...r, moved: true, x: (r.x + r.v[0] * step) | 0, y: (r.y + r.v[1] * step) | 0, z: (r.z + r.v[2] * step) | 0, prev: at(r) };
        if (n.y >= 0) { explode(s, { x: n.x, y: 0, z: n.z }, CANNON_HIT); return null; }
        return n;
      });
      s.missiles = s.missiles.filter((m) => !m.grounded && s.clock - m.expiry <= 0).map((m) => {
        let target = null;
        const lure = m.lure && s.decoys.find((d) => d.id === m.lure);
        if (m.lure) { // drawn off: after the decoy, then the spot where it was last
          const at = lure || m.aim;
          target = { x: word(at.x), y: word(at.y), z: word(at.z) };
        } else if (m.target !== null) {
          const o = objectAt(s, m.target);
          // An aircraft is led by the high bytes of its nose vector.
          if (!o.gone) target = { x: o.x, y: o.y, z: o.z, lead: o.v && o.v.map((v) => v >> 8) };
        }
        const n = rules.missileStep(T, { ...m, target: m.target === null ? 0 : 1 }, dt, s.clock, target);
        n.target = n.target ? m.target : null;
        n.prev = at(m);
        if (lure) n.aim = { x: lure.x, y: lure.y, z: lure.z };
        if (n.y >= 0) { n.y = 0; n.grounded = true; impact(s, n, n.weapon, HIT); }
        return n;
      });
      s.decoys = s.decoys.map((d) => ({ ...d, y: (d.y + dt * 65536) | 0 })).filter((d) => d.y < 0 && s.clock - d.expiry <= 0);
      s.explosions = s.explosions.map((e) => (e && s.clock < e.expiry ? e : null));
    }

    // The first object the projectile's path crosses, or null. Only objects whose centre is within
    // 400h units of it on X and on Z are tested (tree search 3257, called at 97EB).
    function struck(s, p, weapon) {
      const cur = at(p), total = count(s) + s.aircraft.length;
      for (let i = 0; i < total; i++) {
        const o = objectAt(s, i);
        if (o.gone) continue;
        if (Math.abs(s16(o.x - cur[0])) > HIT_REACH || Math.abs(s16(o.z - cur[2])) > HIT_REACH) continue;
        const half = shapes[o.shape].size;
        if (half[1] === 0 && o.code !== 0x2a && weapon !== MRASM) continue;
        const H = weapon === CANNON ? half : half.map((v) => v - (v >> 5));
        if (rules.crosses([o.x, o.y, o.z], H, cur, p.prev)) return i;
      }
      return null;
    }

    // A wreck stands on its lowest point, or lies flat on the ground. The original (9987) puts it
    // half its height up, or at 0 when nothing is below its middle; that leaves one wreck shape
    // floating, so the model's lowest point is used instead.
    function settle(shape) {
      const { size, levels } = shapes[shape];
      if (!size[1]) return 0;
      const drawnAs = levels && levels.filter((l) => l[1] !== null && data.models).map((l) => data.models[l[1]]).pop();
      const low = drawnAs ? Math.max(0, ...drawnAs.verts.map((v) => v[1])) : size[1];
      return -low & 0xffff;
    }
    // Whether the straight line from a to b passes through the box of half sizes H around 0.
    function passes(a, b, H) {
      let from = 0, to = 1;
      for (let i = 0; i < 3; i++) {
        const d = b[i] - a[i];
        if (!d) { if (Math.abs(a[i]) > H[i]) return false; continue; }
        const one = (-H[i] - a[i]) / d, two = (H[i] - a[i]) / d;
        from = Math.max(from, Math.min(one, two));
        to = Math.min(to, Math.max(one, two));
      }
      return from <= to;
    }
    // Flying into an object (97EE): the projectiles' sweep, the box a quarter narrower. An
    // aircraft moves as well, so for it the way of one plane past the other is followed, with its
    // whole box: two fast planes would otherwise step over each other. was: the aircraft before.
    function collide(s, f, was) {
      const p = planeOf(f), cur = at(p), prev = s.last || cur;
      s.last = cur;
      if (off(p, f)) return;
      const total = count(s) + s.aircraft.length;
      for (let i = 0; i < total && !s.crashed; i++) {
        const o = objectAt(s, i);
        if (o.gone) continue;
        const [x, y, z] = shapes[o.shape].size;
        if (y === 0 && o.code !== 0x2a) continue;
        if (i >= count(s)) {
          const before = at(was[i - count(s)]), now = [o.x, o.y, o.z];
          s.crashed = passes([0, 1, 2].map((k) => s16(prev[k] - before[k])), [0, 1, 2].map((k) => s16(cur[k] - now[k])), [x, y, z]);
          continue;
        }
        s.crashed = rules.crosses([o.x, o.y, o.z], [x - (x >> 2), y, z - (z >> 2)], cur, prev);
      }
    }
    function damageObject(s, i, weapon) {
      if (i >= count(s)) {
        const j = i - count(s), a = s.aircraft[j];
        const hit = rules.strike(a.hp, damage[weapon], data.aircraft.points, null);
        s.score += hit.score;
        s.aircraft = s.aircraft.map((v, n) => (n !== j ? v : hit.destroyed ? fell(v) : { ...v, hp: hit.hp }));
        if (hit.destroyed && s.target === i) s.target = null;
        return;
      }
      const o = stateOf(s, i);
      const shape = shapes[o.shape], wreck = replacement(o.shape);
      const hit = rules.strike(o.hp, damage[weapon], shape.points, wreck === null ? null : shapes[wreck].strength, options.originalScoring);
      s.score += hit.score;
      const changed = { ...o, hp: hit.hp };
      if (hit.destroyed) {
        if (wreck === null) changed.removed = true;
        else {
          changed.shape = wreck;
          changed.y = settle(wreck);
        }
      }
      s.scenery[s.theatre] = { ...s.scenery[s.theatre], [i]: changed };
      if (hit.destroyed && s.target === i) s.target = null;
    }

    // Projectile positions wrap at 16 bits, the map does not: true if this one, taken near the
    // plane, is off the map (and must not hit the far side).
    function off(p, f) {
      const px = whole(f.xExt, f.x), pz = whole(f.zExt, f.z);
      return outsideZone(px + s16(word(p.x) - f.x), pz + s16(word(p.z) - f.z));
    }

    function hits(s, f) {
      s.rounds = s.rounds.map((r) => {
        if (!r) return null;
        const i = off(r, f) ? null : struck(s, r, CANNON);
        if (i === null) return r;
        explode(s, r, CANNON_HIT);
        damageObject(s, i, CANNON);
        return null;
      });
      s.missiles = s.missiles.filter((m) => {
        const i = off(m, f) ? null : struck(s, m, m.weapon);
        if (i === null) return true;
        impact(s, m, m.weapon, HIT);
        damageObject(s, i, m.weapon);
        return false;
      });
    }

    // An object in the plane's view space: right, up and ahead in whole units.
    function seen(f, o) {
      const turn = 2 * Math.PI / 65536;
      const h = -s16(f.heading) * turn, p = s16(f.pitch) * turn, b = -s16(f.bank) * turn; // compass, nose up, right wing down
      const d = [s16(o.x) - s16(f.x), -s16(o.y) - (f.alt + f.altFrac / 65536), s16(o.z) - s16(f.z)];
      const ahead = [Math.sin(h) * Math.cos(p), Math.sin(p), Math.cos(h) * Math.cos(p)];
      const right = [Math.cos(h), 0, -Math.sin(h)], up = [-Math.sin(h) * Math.sin(p), Math.cos(p), -Math.cos(h) * Math.sin(p)];
      const dot = (v) => v[0] * d[0] + v[1] * d[1] + v[2] * d[2];
      const x = dot(right), y = dot(up), c = Math.cos(b), n = Math.sin(b);
      return [x * c - y * n, y * c + x * n, dot(ahead)];
    }
    // Is it being drawn: inside the range square and in the picture (by its largest half size).
    function drawn(s, f, i) {
      const o = objectAt(s, i);
      // Not the copy of an object wrapped across the edge of the map.
      if (Math.abs(s16(o.x) - s16(f.x)) > 32767 || Math.abs(s16(o.z) - s16(f.z)) > 32767) return null;
      if (o.gone || outsideZone(whole(f.xExt, f.x), whole(f.zExt, f.z))) return null;
      const reach = reachOf(f.alt);
      if (Math.max(Math.abs(s16(o.x) - s16(f.x)), Math.abs(s16(o.z) - s16(f.z))) > reach) return null;
      const v = seen(f, o), r = Math.max(...shapes[o.shape].size);
      if (v[2] <= 0 || Math.abs(v[0]) - r > v[2] * SEEN.x || Math.abs(v[1]) - r > v[2] * SEEN.y) return null;
      return v;
    }
    const half = (v) => Math.floor(v / 2);
    function candidate(s, f) {
      const kind = T.lockClass[s.weapon];
      if (kind !== 0 && kind !== 1) return null;
      const box = BOX[kind], far = T.range[s.weapon] + (T.range[s.weapon] >> 1);
      let found = null;
      const total = count(s) + s.aircraft.length;
      for (let i = 0; i < total; i++) {
        const o = objectAt(s, i);
        if (o.gone || o.wreck) continue; // destroyed objects are not picked again
        if (kind === 1 ? i >= count(s) || o.code >= 0x69 || !T.eligible[o.code] : i < count(s) || !AIR_CODES.includes(o.code)) continue;
        const v = drawn(s, f, i);
        if (v && half(v[0]) >= -box && half(v[0]) < box && half(v[1]) >= -box && half(v[1]) < box && half(v[2]) < far) found = i; // the last one wins
      }
      return found;
    }
    function lock(s, f) {
      const v = s.target === null ? null : drawn(s, f, s.target);
      if (!v) s.target = candidate(s, f);
      const now = s.target === null ? null : drawn(s, f, s.target);
      const depth = now ? half(now[2]) : null;
      s.near = depth !== null && depth < 400;
      s.launchReady = depth !== null && depth >= 400 && depth <= T.range[s.weapon] && s.missiles.length < MISSILES;
    }

    function fire(s, f) {
      const p = planeOf(f), w = s.weapon;
      if (!loaded(s, w)) return;
      // Damage to the weapon system (3A41): the launch finds it cannot and goes back to the cannon.
      if (w !== CANNON && s.damage & threat.DAMAGE.cannonOnly) { s.weapon = CANNON; s.target = null; return; }
      if (w === CANNON) {
        const slot = s.rounds.indexOf(null);
        if (slot < 0 || s.clock < s.gunReady) return;
        s.gunReady = s.clock + CANNON_GAP;
        s.rounds[slot] = { x: p.x, y: p.y, z: p.z, v: rules.cannonDirection(T, p.flightPitch, p.flightHeading), prev: at(p), expiry: s.clock + CANNON_LIFE };
        if (options.counting) s.cannon--;
        return;
      }
      if (s.missiles.length >= MISSILES) return;
      const rear = T.speed[w] < 0;
      const pitch = rear ? p.pitch ^ 0x7fe : p.pitch, heading = rear ? p.heading ^ 0x400 : p.heading, bank = p.bank;
      const m = {
        weapon: w, enemy: false, x: p.x, y: p.y, z: p.z, pitch, heading, bank, pa: 0, ha: (heading << 5) & 0xffff, ra: 0,
        v: rules.forward(T, pitch, heading), speed: Math.abs(T.speed[w]), limit: 0xff,
        expiry: s.clock + T.life[w], start: s.clock + GUIDE_AFTER, target: rear ? null : s.target,
      };
      if (w < 6) { // carried under the wings: to one side, then the other
        const turn = Math.PI / 1024, h = heading * turn, q = pitch * turn, b = bank * turn;
        const level = [Math.cos(h), 0, -Math.sin(h)], up = [Math.sin(h) * Math.sin(q), -Math.cos(q), Math.cos(h) * Math.sin(q)];
        const side = level.map((v, i) => Math.round((v * Math.cos(b) + up[i] * Math.sin(b)) * 32767) * 84 * s.side);
        m.x = (m.x + side[0]) | 0; m.y = (m.y + side[1]) | 0; m.z = (m.z + side[2]) | 0;
        s.side = -s.side;
      }
      m.prev = at(m);
      s.missiles = [...s.missiles, m];
      // A missile sent at an aircraft warns it (3AF5).
      const j = m.target === null ? -1 : m.target - count(s);
      if (j >= 0) s.aircraft = s.aircraft.map((a, n) => (n === j ? { ...a, hunted: true } : a));
      if (options.counting) s.stores = s.stores.map((n, i) => (i === w ? n - 1 : n));
    }

    function decoy(s, f, kind) {
      if (!s[kind]) return;
      const p = planeOf(f);
      s[kind]--;
      const d = { id: ++s.decoyId, kind, x: p.x, y: p.y, z: p.z, expiry: s.clock + DECOY_LIFE };
      s.decoys = [...s.decoys, d];
      threat.decoyed(s, d);
    }

    function keys(s, f, controls) {
      if (controls.next) {
        let w = s.weapon;
        do { w = w >= CANNON ? 0 : w + 1; } while (!loaded(s, w) && w !== s.weapon);
        s.weapon = w;
        s.target = null; s.near = false; s.launchReady = false;
      }
      if (controls.fire) fire(s, f);
      if (controls.chaff) decoy(s, f, 'chaff');
      if (controls.flare) decoy(s, f, 'flare');
      if (controls.search) { s.target = null; lock(s, f); }
      if (controls.radar) s.range = (s.range + 1) % RANGES.length;
    }

    // One frame. flight: the flight state after its step (flight/core.js). controls:
    // { fire, next, chaff, flare, search, radar }: true for a press in this frame.
    function advance(state, flight, controls = {}, ticks = 2) {
      const dt = Math.max(1, Math.min(25, Math.round(ticks)));
      const s = { ...state, clock: state.clock + dt, scenery: [...state.scenery], explosions: [...state.explosions] };
      // The plane as the enemy sees it.
      const plane = planeOf(flight);
      plane.v = rules.forward(T, plane.pitch, plane.heading);
      plane.speed = flight.speed || 0;
      plane.outside = outsideZone(whole(flight.xExt, flight.x), whole(flight.zExt, flight.z));
      drive(s, dt);
      move(s, dt, plane);
      // Nothing can be hit from outside the war zone.
      if (!plane.outside) hits(s, flight);
      collide(s, flight, state.aircraft);
      threat.fly(T, s, plane, dt, (state, p) => explode(state, p, HIT));
      threat.burn(s, plane, (state, p) => explode(state, p, HIT));
      const ground = data.unitsFrom === undefined ? [] : placed[s.theatre].slice(data.unitsFrom).map((o, i) => ({ ...here(s, data.unitsFrom + i), i: data.unitsFrom + i, gone: stateOf(s, data.unitsFrom + i).removed }));
      s.threat = !plane.outside && threat.threatened(s, plane, ground);
      // Ground launchers: the quick mission has none.
      if (data.unitsFrom !== undefined && !plane.outside) {
        const left = beat(s, dt) ? threat.launch(T, s, plane, ground) : null;
        if (left) {
          s.scenery[s.theatre] = { ...s.scenery[s.theatre], [left.i]: { ...stateOf(s, left.i), removed: true } };
          if (s.target === left.i) s.target = null;
        }
      }
      lock(s, flight);
      keys(s, flight, controls);
      if (plane.outside) s.target = null; // nothing to lock from outside the war zone
      return s;
    }

    // The words of a message, from the player's program.
    const say = (name) => name && ((data.text && data.text[name]) || name);

    // What the pictures and the cockpit need (the drawing code reads nothing else of the state).
    function view(state) {
      const s = state, target = s.target === null ? null : objectAt(s, s.target);
      const kind = T.lockClass[s.weapon];
      const count = s.weapon === CANNON ? s.cannon * 10 : s.stores[s.weapon];
      return {
        clock: s.clock, weapon: s.weapon, score: s.score,
        scenery: s.scenery[s.theatre], moved: s.moved, rounds: s.rounds.filter((r) => r && r.moved), missiles: s.missiles, incoming: s.incoming,
        crashed: s.crashed, damage: s.damage, threat: !!s.threat, broken: s.broken, hudDead: s.gutted, fireLamps: s.fireLamps, decoys: s.decoys,
        explosions: s.explosions.filter(Boolean),
        aircraft: s.aircraft.filter((a) => !a.gone), kills: s.kills,
        // A mission's ground units, for the radar.
        ground: data.unitsFrom === undefined ? [] : placed[s.theatre].slice(data.unitsFrom).map((o, i) => here(s, data.unitsFrom + i)).filter((o, i) => !stateOf(s, data.unitsFrom + i).removed)
          .map((o) => ({ x: s16(o.x) * 65536, y: s16(o.y) * 65536, z: s16(o.z) * 65536 })),
        message: say(s.clock < s.warn ? s.warning : s.clock < s.splash ? 'splash' : null),
        hud: {
          sight: s.weapon === CANNON ? 'gun' : kind === 0 ? 'air' : 'cross',
          count: s.weapon === CANNON ? String(count).padStart(4, '0') : String(count).padStart(2, '0'),
          target: !(s.damage & threat.DAMAGE.noTargetInfo) && target && { x: s16(target.x), y: target.y > 32767 ? target.y - 65536 : target.y, z: s16(target.z) },
          ready: s.launchReady, near: s.near,
        },
        cannon: s.cannon * 10, chaff: s.chaff, flare: s.flare, range: RANGES[s.range], arm: s.launchReady,
      };
    }

    return { start, advance, view, shapes, placed };
  }

  const api = { createCombat, CANNON, MAVERICK, MRASM, LOADS };
  if (typeof module !== 'undefined') module.exports = api;
  else globalThis.Combat = api;
})();
