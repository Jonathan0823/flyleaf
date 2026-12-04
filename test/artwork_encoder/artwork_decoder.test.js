// Run with: node --test test/artwork_encoder/*.test.js
// Seam under test: ArtworkDecoder.decode(bmp bytes) -> {width, height, rgba}, round-tripped with the encoder.
const test = require('node:test');
const assert = require('node:assert');
const { encode } = require('../../src/network/html/js/artwork-encoder.js');
const { decode } = require('../../src/network/html/js/artwork-decoder.js');

function solid(w, h, g) {
  const data = new Uint8ClampedArray(w * h * 4);
  for (let i = 0; i < w * h; i++) data.set([g, g, g, 255], i * 4);
  return { data, width: w, height: h };
}

test('round trip: each of the four levels decodes to its gray', () => {
  for (const g of [0, 85, 170, 255]) {
    const out = decode(encode({ ...solid(8, 4, g), targetWidth: 8, targetHeight: 4 }));
    assert.strictEqual(out.width, 8);
    assert.strictEqual(out.height, 4);
    for (let i = 0; i < 32; i++) assert.deepStrictEqual([...out.rgba.slice(i * 4, i * 4 + 4)], [g, g, g, 255]);
  }
});

test('round trip keeps pixel positions and handles row padding (width 5)', () => {
  const w = 5, h = 2, data = new Uint8ClampedArray(w * h * 4);
  const grays = [0, 85, 170, 255, 0, 255, 170, 85, 0, 85];
  grays.forEach((g, i) => data.set([g, g, g, 255], i * 4));
  const out = decode(encode({ data, width: w, height: h, targetWidth: w, targetHeight: h }));
  assert.deepStrictEqual(Array.from({ length: 10 }, (_, i) => out.rgba[i * 4]), grays);
});

test('bottom-up BMPs (positive height) are flipped to top-down', () => {
  const bmp = encode({ ...solid(4, 2, 0), targetWidth: 4, targetHeight: 2 });
  bmp[70] = 0xff; // row 0 pixels all index 3 (white)
  const td = decode(bmp);
  assert.strictEqual(td.rgba[0], 255);
  bmp[22] = 2; bmp[23] = 0; bmp[24] = 0; bmp[25] = 0; // height +2 => bottom-up
  const bu = decode(bmp);
  assert.strictEqual(bu.rgba[0], 0);
  assert.strictEqual(bu.rgba[4 * 4], 255); // stored row 0 is the last visual row
});

test('rejects anything that is not a 2 bpp BMP', () => {
  assert.throws(() => decode(new Uint8Array([1, 2, 3])), /BMP/);
  const bmp = encode({ ...solid(4, 4, 0), targetWidth: 4, targetHeight: 4 });
  bmp[28] = 8;
  assert.throws(() => decode(bmp), /1 or 2 bpp/);
  assert.throws(() => decode(bmp.slice(0, 80).fill(0, 0, 0)), /BMP/);
});

test('round trip of a 1 bpp BMP (width 37 for padding)', () => {
  const w = 37, h = 3, data = new Uint8ClampedArray(w * h * 4);
  const grays = [];
  for (let i = 0; i < w * h; i++) { const g = (i * 7) % 3 === 0 ? 0 : 255; grays.push(g); data.set([g, g, g, 255], i * 4); }
  const out = decode(encode({ data, width: w, height: h, targetWidth: w, targetHeight: h, bits: 1 }));
  assert.strictEqual(out.width, w);
  assert.deepStrictEqual(Array.from({ length: w * h }, (_, i) => out.rgba[i * 4]), grays);
});
