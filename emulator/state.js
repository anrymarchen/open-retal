// Reads the running original's flight values over DOSBox's local memory interface.
// node state.js [seconds] : one line per half second
// Variable addresses are taken from the instructions that use them (found by pattern in X.EXE).
const fs = require('fs'), path = require('path');
const exe = fs.readFileSync(path.join(__dirname, 'game/RETAL/X.EXE')).subarray(512);
const at = (hex, from = 0, to = exe.length) => {
  const b = hex.split(' ').map((h) => (h === '??' ? -1 : parseInt(h, 16)));
  for (let i = from; i < to - b.length; i++) if (b.every((v, k) => v < 0 || exe[i + k] === v)) return i;
  throw new Error('pattern not found: ' + hex);
};
const w = (o) => exe.readUInt16LE(o);
const y = at('f7 d2 f7 d8 83 da ff a3 ?? ?? 87 16 ?? ??');
const x = at('01 06 ?? ??', y, y + 60), xh = at('a1 ?? ??', x, x + 20);
const z = at('01 06 ?? ??', x + 4, x + 70), zh = at('a1 ?? ??', z, z + 20);
const adr = { x: w(xh + 1), y: w(y + 12), z: w(zh + 1) };
const api = 'http://127.0.0.1:8086/api/v1/';
const mem = async (p) => Buffer.from(await (await fetch(`${api}memory/${p}`, { headers: { Accept: 'application/octet-stream' } })).arrayBuffer());
module.exports = { exe, at, adr, mem, api, async base() {
  // The program is loaded unchanged except for patched operands: find a stable run of its code.
  const all = await mem('0/0x100000');
  const probe = exe.subarray(0x163a - 0x200 + 0x200, 0x163a + 0x100);
  const i = all.indexOf(probe);
  if (i < 0) throw new Error('game not found in memory');
  return { base: i - 0x163a, all };
} };
if (require.main === module) (async () => {
  const { base, all } = await module.exports.base();
  console.log('load address', base.toString(16), 'x,y,z at', Object.values(adr).map((a) => a.toString(16)).join());
  const n = Math.min(40, 2 * (+process.argv[2] || 1));
  for (let i = 0; i < n; i++) {
    const v = [];
    for (const a of Object.values(adr)) v.push((await mem(`${base + a}/2`)).readInt16LE(0));
    console.log('X', v[0], 'Y(down)', v[1], 'Z', v[2]);
    if (i < n - 1) await new Promise((r) => setTimeout(r, 500));
  }
})().catch((e) => { console.error(e.message); process.exit(1); });
