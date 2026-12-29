'use strict';
// Test aid: stops the running original's plane where it is (the game has no
// use for it, so the writes to position and attitude are replaced by NOPs in
// memory only), places it, and prints the state used for a comparison.
// node freeze.js on|off|state [x z altitude [bearing pitch bank]]   (degrees)
const fs = require('fs');
const { exe, at, adr, api, mem, base } = require('./state.js');
const w = (o) => exe.readUInt16LE(o);
const y = at('f7 d2 f7 d8 83 da ff a3 ?? ?? 87 16 ?? ??');
let up = -1;
for (let i = y - 8; i < y; i++) if (exe[i] === 0x89 && exe[i + 1] === 0x16) up = w(i + 2);
const hi = [at('10 26 ?? ??', y, y + 90)];
hi.push(at('10 26 ?? ??', hi[0] + 4, hi[0] + 60));
// Attitude is kept in operands of "mov ax,imm" instructions.
const operand = (pattern, skip) => at(pattern) + skip;
const bank = operand('b8 ?? ?? e8 ?? ?? 8b f0 2b d2 fe c4', 1);
const heading = operand('b8 ?? ?? e8 47 04', 1);
const pitch = operand('d1 d2 b8 ?? ?? 03 c2', 3);
const speed = operand('b8 ec ff 2b 06 ?? ?? bb ?? ??', 8);
const throttle = w(at('d1 e0 d1 e0 d1 e0 d1 e0 f7 e1 29 06') - 2);
const fuel = w(at('d1 e0 d1 e0 d1 e0 d1 e0 f7 e1 29 06') + 16);
const written = [w(y + 8), w(y + 12), up, adr.x, adr.z, w(hi[0] + 2), w(hi[1] + 2), bank, heading, pitch];
// Every instruction in the flight code that stores to one of those addresses.
const writers = [];
for (let i = 0x4f00; i < 0x5700; i++) {
  const [op, m] = [exe[i], exe[i + 1]];
  const long = [0x89, 0x01, 0x11, 0x29, 0x19, 0x87].includes(op) && (m & 0xc7) === 0x06 ? 4 : op === 0x10 && m === 0x26 ? 4 : op === 0xa3 ? 3 : 0;
  if (long && written.includes(w(i + long - 2))) writers.push([i, long]);
}

async function main() {
  const [cmd = 'state', ...n] = process.argv.slice(2);
  const { base: b } = await base();
  const put = async (a, d) => {
    const r = await fetch(`${api}memory/${b + a}`, { method: 'PUT', headers: { 'Content-Type': 'application/octet-stream' }, body: d });
    if (!r.ok) throw new Error(`write refused: ${r.status}`);
  };
  const word = (v) => { const d = Buffer.alloc(2); d.writeUInt16LE(v & 0xffff); return d; };
  if (cmd === 'on') for (const [i, len] of writers) await put(i, Buffer.alloc(len, 0x90));
  if (cmd === 'off') for (const [i, len] of writers) await put(i, exe.subarray(i, i + len));
  if (n.length) {
    const [x, z, h, bearing, p, r] = n.map(Number);
    await put(up, word(h)); await put(adr.y, word(-h)); await put(adr.x, word(x)); await put(adr.z, word(z));
    for (const [i, v] of [[hi[0], x], [hi[1], z]]) await put(w(i + 2), Buffer.from([(v << 16 >> 16) < 0 ? 255 : 0]));
    if (n.length > 3) {
      await put(heading, word(Math.round(-bearing * 65536 / 360)));
      await put(pitch, word(Math.round(p * 65536 / 360)));
      await put(bank, word(Math.round(r * 65536 / 360)));
    }
  }
  const get = async (a) => (await mem(`${b + a}/2`)).readInt16LE(0);
  const s = {};
  for (const [k, a] of Object.entries({ x: adr.x, down: adr.y, z: adr.z, heading, pitch, bank, speed, throttle, fuel,
    west: 0x3580, south: 0x3588 /* wind drift of the clouds, X.EXE v2 only */ })) s[k] = await get(a);
  console.log(JSON.stringify(s), cmd === 'on' ? `${writers.length} writes stopped` : '');
}
main().catch((e) => { console.error(e.message); process.exit(1); });
