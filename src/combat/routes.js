'use strict';
// The routes of a mission's vehicles, as X.EXE holds them (read from its code, docs/missions.md):
// a short script of speeds and places to go to, measured from where the vehicle starts, over and
// over. Headless: state in, new state out.
(function () {
  const s8 = (v) => (v << 24) >> 24, s16 = (v) => (v << 16) >> 16;
  const TABLE = 0x4ee7, BY_MISSION = 0x4704, LISTS = 0x46c6, TRAIN_MISSION = 46;

  // img: the program image (X.EXE without its header). The route of each unit type in a mission.
  function routesOf(img, mission) {
    const word = (o) => img[o] | (img[o + 1] << 8), out = {};
    for (let k = LISTS + img[BY_MISSION + mission], n = 0; n < 32; k++, n++) {
      const entry = TABLE + 2 * (img[k] & 0x7f), code = word(entry), init = word(entry + 4);
      // The unit type's set-up starts by loading the address of its route.
      let at = img[init] === 0xb8 ? word(init + 1) : img[init] === 0xbf ? word(word(init + 1)) : 0;
      if (at === 0x4d78 && mission !== TRAIN_MISSION) at = 0x4d6e; // the same test as the program's
      if (at && !(code in out)) {
        const route = read(img, at);
        if (route.some((op) => op.to || op.at)) out[code] = route;
      }
      if (img[k] & 0x80) break;
    }
    return out;
  }

  function read(img, at) {
    const word = (o) => s16(img[o] | (img[o + 1] << 8)), ops = [];
    let p = img[at] === 0x12 ? at + 1 : at;
    while (ops.length < 64) {
      const op = img[p];
      if (op === 2) { ops.push({ speed: s8(img[p + 1]) }); p += 2; }
      else if (op === 4) { ops.push({ to: [word(p + 1), word(p + 3)] }); p += 5; }
      else if (op === 6) { ops.push({ to: [word(p + 1), word(p + 3)] }); p += 7; }
      else if (op === 8) { ops.push({ at: [word(p + 1), word(p + 3)] }); p += 5; } // a place on the map
      else if (op === 0) { ops.push({ to: [0, 0] }); break; } // home, then from the top
      else break;
    }
    return ops;
  }

  const start = (x, z) => ({ x, z, from: [x, z], op: 0, speed: 0, face: 0 });
  // Which way a vehicle looks going by (dx, dz): 0 north, 1 east, 2 south, 3 west. At a speed
  // below 0 it goes backwards, as the program does.
  const facing = (dx, dz, speed) => ((Math.abs(dx) > Math.abs(dz) ? (dx > 0 ? 1 : 3) : (dz > 0 ? 0 : 2)) + (speed < 0 ? 2 : 0)) % 4;

  // One frame of `dt` hundredths of a second. A speed of 8 is one unit a hundredth.
  function advance(unit, route, dt) {
    const n = { ...unit };
    for (let turns = 0; turns <= route.length; turns++) {
      const op = route[n.op];
      if (op.speed !== undefined) { n.speed = op.speed; n.op = (n.op + 1) % route.length; continue; }
      // Places are on the game's 16-bit map: the short way there.
      const short = (v) => v - 65536 * Math.round(v / 65536);
      const [dx, dz] = (op.at ? [op.at[0] - n.x, op.at[1] - n.z] : [n.from[0] + op.to[0] - n.x, n.from[1] + op.to[1] - n.z]).map(short);
      const far = Math.hypot(dx, dz), step = Math.abs(n.speed) * dt / 8;
      if (far >= 1) n.face = facing(dx, dz, n.speed);
      if (far <= step) { n.x += dx; n.z += dz; n.op = (n.op + 1) % route.length; if (far === 0) continue; }
      else { n.x += dx * step / far; n.z += dz * step / far; }
      break;
    }
    return n;
  }

  const api = { routesOf, advance, start };
  if (typeof module !== 'undefined') module.exports = api;
  else globalThis.Routes = api;
})();
