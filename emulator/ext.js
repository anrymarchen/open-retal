// Test aid: sets the overflow bytes of X and Z in the running game: node ext.js X Z  (0 or 255)
const { api, base, mem } = require('./state.js');
(async () => { const { base: b } = await base();
  await fetch(`${api}memory/${b + 0x5340}`, { method: 'PUT', headers: { 'Content-Type': 'application/octet-stream' }, body: Buffer.from(process.argv.slice(2, 4).map(Number)) });
  console.log([...await mem(`${b + 0x5340}/2`)].join(), 'outside', (await mem(`${b + 0xfc96}/1`))[0] & 1);
})();
