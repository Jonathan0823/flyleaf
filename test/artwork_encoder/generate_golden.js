// Regenerates the golden fixture used by test/artwork_bmp (host gtest).
// Run from the repo root after an intentional encoder change:
//   node test/artwork_encoder/generate_golden.js
// Also writes golden_1bit_480x800.bmp (1 bpp).
// Source is 960x1600: top-left black, top-right 85, bottom-left 170, bottom-right white.
const fs = require('node:fs');
const path = require('node:path');
const { encode } = require('../../src/network/html/js/artwork-encoder.js');

const width = 960, height = 1600;
const data = new Uint8ClampedArray(width * height * 4);
for (let y = 0; y < height; y++) {
  for (let x = 0; x < width; x++) {
    const g = [[0, 85], [170, 255]][y < height / 2 ? 0 : 1][x < width / 2 ? 0 : 1];
    data.set([g, g, g, 255], (y * width + x) * 4);
  }
}
const bmp = encode({ data, width, height, targetWidth: 480, targetHeight: 800 });
const out = path.join(__dirname, '..', 'artwork_bmp', 'golden_480x800.bmp');
fs.mkdirSync(path.dirname(out), { recursive: true });
fs.writeFileSync(out, bmp);
console.log('wrote', out, bmp.length, 'bytes');

// 1-bit fixture: top-left black, top-right white, bottom-left white, bottom-right black.
const bw = new Uint8ClampedArray(width * height * 4);
for (let y = 0; y < height; y++) {
  for (let x = 0; x < width; x++) {
    const g = (y < height / 2) === (x < width / 2) ? 0 : 255;
    bw.set([g, g, g, 255], (y * width + x) * 4);
  }
}
const bmp1 = encode({ data: bw, width, height, targetWidth: 480, targetHeight: 800, bits: 1 });
const out1 = path.join(__dirname, '..', 'artwork_bmp', 'golden_1bit_480x800.bmp');
fs.writeFileSync(out1, bmp1);
console.log('wrote', out1, bmp1.length, 'bytes');
