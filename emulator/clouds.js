// Measures how the clouds move in the running original (Middle East quick mission).
const { base, mem } = require('./state.js');
const heights = [-3704, -3704, -3504, -3404, -3404]; // first clouds of the area
(async () => {
  const { all } = await base();
  // A live object holds X, Y, Z four bytes apart; clouds lie at a fixed stride.
  let found = null;
  for (let i = 0; i < 0x9f000 && !found; i++) if (all.readInt16LE(i) === heights[0]) {
    for (let s = 20; s < 130; s++) if (heights.every((h, k) => all.readInt16LE(i + k * s) === h)) { found = [i, s]; break; }
  }
  if (!found) throw new Error('clouds not found in memory');
  const [at, stride] = found;
  console.log('first cloud Y at', at.toString(16), 'stride', stride);
  const t0 = Date.now();
  for (let n = 0; n < 6; n++) {
    const b = await mem(`${at - 4}/${stride * 3 + 12}`);
    const p = [0, 1, 2].map((k) => [0, 4, 8].map((o) => b.readInt16LE(k * stride + o)).join('/'));
    console.log(((Date.now() - t0) / 1000).toFixed(2) + 's', p.join('  '));
    await new Promise((r) => setTimeout(r, 1000));
  }
})().catch((e) => { console.error(e.message); process.exit(1); });
