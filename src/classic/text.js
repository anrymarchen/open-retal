'use strict';
// The original's words, read from the player's X.EXE: none of them are kept in this repository.
// A string's characters are 7 bit; a byte from 68h up stands for a phrase (pointer table at
// 5CE8h + 2 * byte); bit 7 marks the last character; a byte under 20h is a control code.
// Offsets are into the program image (the file without its 512 byte header), this version of it.
(function () {
  const PHRASES = 0x5ce8, SLOTS = 0xb461;
  // Panel messages, by slot number. The first byte of each is its column.
  const MESSAGES = { eject: 0x08, infrared: 0x0a, radar: 0x0c, splash: 0x0e, closing: 0x14, structure: 0x26, outside: 0x28 };
  const STRINGS = { vector: 0xabf9, forZone: 0xac01, outcome: 0xf7c9, ejected: 0xf804, altitude: 0xaa10, ejecting: 0xaa1a, crashed: 0xf85d, score: 0xf904, kills: 0xf4a7 };

  function readText(img, at, depth = 0) {
    const word = (o) => img[o] | (img[o + 1] << 8);
    let p = at, text = '';
    while ((img[p] & 0x7f) < 0x20 && p < at + 4) p++; // codes before the words
    for (const end = p + 80; p < end; p++) {
      const c = img[p] & 0x7f;
      if (c < 0x20) break;
      text += c >= 0x68 && depth < 4 ? readText(img, word(PHRASES + 2 * c), depth + 1) : String.fromCharCode(c);
      if (img[p] & 0x80) break;
    }
    return text;
  }

  function loadTexts(img) {
    const word = (o) => img[o] | (img[o + 1] << 8);
    const out = {};
    for (const [name, slot] of Object.entries(MESSAGES)) out[name] = readText(img, word(SLOTS + slot) + 1);
    for (const [name, at] of Object.entries(STRINGS)) out[name] = readText(img, at);
    return out;
  }

  if (typeof module !== 'undefined') module.exports = { loadTexts, readText };
  else globalThis.loadTexts = loadTexts;
})();
