// Compares the depth the running original stores for its clouds with the true
// distance ahead, for a plane held by freeze.js: node depth.js
const { base, mem } = require('./state.js');
(async () => {
  const { base: b, all } = await base();
  const w = (a) => all.readInt16LE(b + a), stride = 51;
  const heights = [-3704, -3704, -3504, -3404, -3404];
  let at = 0;
  for (let i = 0; i < 0x9f000 && !at; i++) if (heights.every((h, k) => all.readInt16LE(i + k * stride) === h)) at = i;
  const x = w(0x3a1e), z = w(0x3a32), y = w(0x3a28), head = w(0x5214) * Math.PI / 32768, pitch = w(0x517f) * Math.PI / 32768;
  const f = [-Math.sin(head) * Math.cos(pitch), Math.sin(pitch), Math.cos(head) * Math.cos(pitch)], s16 = (v) => (v << 16) >> 16;
  console.log('halving code', all.subarray(b + 0xbcd2, b + 0xbcd4).toString('hex'), 'range', all.readUInt16LE(b + 0xf136));
  for (let k = 0; k < 22; k++) {
    const o = at + k * stride, r = (n) => all.readInt16LE(o - 0x12 + n);
    const d = [s16(r(0xe) - w(0x3580) - x), -(r(0x12) - y), s16(r(0x16) - w(0x3588) - z)];
    const depth = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    if (depth > 2000 && Math.max(Math.abs(d[0]), Math.abs(d[2])) < 16000) console.log('true', Math.round(depth), 'stored', r(0x22), 'ratio', (depth / r(0x22)).toFixed(3));
  }
})().catch((e) => { console.error(e.message); process.exit(1); });
