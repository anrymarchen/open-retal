const { grab, flightPalette } = require('./grab');
for (const f of process.argv.slice(2)) {
  const p = grab(f, flightPalette(2)).pixels, out = [];
  for (let y = 6; y < 104; y++) for (let x = 120; x < 200; x++) {
    let n = 0; while (p[y * 320 + x + n] === 15) n++;
    if (n >= 20) out.push(`line y${y} x${x}..${x + n - 1}`);
    x += n;
  }
  console.log(f.split('/').pop(), out.join('; '));
  for (let y = 6; y < 100; y++) { const s = [...p.subarray(y * 320 + 130, y * 320 + 142)].map((v) => (v === 15 ? '#' : '.')).join(''); if (s.includes('#') && f.includes(process.env.SHOW || 'none')) console.log(y, s); }
}
