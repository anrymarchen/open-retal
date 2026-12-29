// node place.js X Z ALTITUDE : moves the plane in the running original (test aid)
const { exe, at, adr, api, base } = require('./state.js');
(async () => {
  const { base: b } = await base();
  const y = at('f7 d2 f7 d8 83 da ff a3 ?? ?? 87 16 ?? ??');
  let up = -1; // "mov [altitude],dx" just before the negation
  for (let i = y - 8; i < y; i++) if (exe[i] === 0x89 && exe[i + 1] === 0x16) up = exe.readUInt16LE(i + 2);
  if (up < 0) throw new Error('altitude variable not found');
  // X and Z carry a fifth byte beyond 32 bits; both must match the sign.
  const cx = at('10 26 ?? ??', y, y + 90), cz = at('10 26 ?? ??', cx + 4, cx + 60);
  const put = async (a, v) => { const d = Buffer.alloc(2); d.writeInt16LE(v);
    const r = await fetch(`${api}memory/${b + a}`, { method: 'PUT', headers: { 'Content-Type': 'application/octet-stream' }, body: d });
    if (!r.ok) throw new Error(`write refused: ${r.status} ${await r.text()}`); };
  const [X, Z, H] = process.argv.slice(2).map(Number);
  await put(up, H); await put(adr.y, -H); await put(adr.x, X); await put(adr.z, Z);
  for (const [i, v] of [[cx, X], [cz, Z]]) await fetch(`${api}memory/${b + exe.readUInt16LE(i + 2)}`, { method: 'PUT', headers: { 'Content-Type': 'application/octet-stream' }, body: Buffer.from([v < 0 ? 255 : 0]) });
})().catch((e) => { console.error(e.message); process.exit(1); });
