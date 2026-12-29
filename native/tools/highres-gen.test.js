'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const { header, OUT } = require('./highres-gen');

test('the C version has the shaders and look numbers of the JavaScript', () => {
  assert.strictEqual(fs.readFileSync(OUT, 'utf8').replace(/\r/g, ''), header(), 'run: node native/tools/highres-gen.js');
});
