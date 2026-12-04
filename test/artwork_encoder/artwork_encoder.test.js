// Run with: node --test test/artwork_encoder/*.test.js
// Seam under test: ArtworkEncoder.encode(rgba pixels + options) -> BMP bytes.
const test = require('node:test');
const assert = require('node:assert');
const { encode } = require('../../src/network/html/js/artwork-encoder.js');

// Solid-colour RGBA source of w x h pixels.
function solid(w, h, r, g, b) {
  const data = new Uint8ClampedArray(w * h * 4);
  for (let i = 0; i < w * h; i++) data.set([r, g, b, 255], i * 4);
  return { data, width: w, height: h };
}

const le16 = (b, o) => b[o] | (b[o + 1] << 8);
const le32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
const sle32 = (b, o) => le32(b, o) | 0;
// 2-bit palette index of pixel (x, y) in a top-down 2 bpp BMP.
function index(bmp, x, y) {
  const w = sle32(bmp, 18);
  const rowBytes = Math.floor((w * 2 + 31) / 32) * 4;
  const byte = bmp[le32(bmp, 10) + y * rowBytes + (x >> 2)];
  return (byte >> (6 - (x % 4) * 2)) & 3;
}

test('header matches the firmware 2-bit BMP contract', () => {
  const bmp = encode({ ...solid(8, 8, 0, 0, 0), targetWidth: 4, targetHeight: 4 });
  assert.strictEqual(String.fromCharCode(bmp[0], bmp[1]), 'BM');
  assert.strictEqual(le32(bmp, 2), bmp.length);
  assert.strictEqual(le32(bmp, 10), 70); // pixel data offset
  assert.strictEqual(le32(bmp, 14), 40); // BITMAPINFOHEADER
  assert.strictEqual(sle32(bmp, 18), 4);
  assert.strictEqual(sle32(bmp, 22), -4); // negative height = top-down
  assert.strictEqual(le16(bmp, 26), 1); // planes
  assert.strictEqual(le16(bmp, 28), 2); // bits per pixel
  assert.strictEqual(le32(bmp, 30), 0); // BI_RGB
  assert.strictEqual(le32(bmp, 46), 4); // colours used
  const palette = [];
  for (let i = 0; i < 4; i++) palette.push([...bmp.slice(54 + i * 4, 58 + i * 4)]);
  assert.deepStrictEqual(palette, [
    [0, 0, 0, 0],
    [85, 85, 85, 0],
    [170, 170, 170, 0],
    [255, 255, 255, 0],
  ]);
});

test('output size matches portrait and landscape targets', () => {
  const portrait = encode({ ...solid(10, 10, 9, 9, 9), targetWidth: 480, targetHeight: 800 });
  assert.strictEqual(sle32(portrait, 18), 480);
  assert.strictEqual(sle32(portrait, 22), -800);
  assert.strictEqual(portrait.length, 70 + 120 * 800); // 480 px * 2 bit = 120 bytes per row
  const landscape = encode({ ...solid(10, 10, 9, 9, 9), targetWidth: 800, targetHeight: 480 });
  assert.strictEqual(sle32(landscape, 18), 800);
  assert.strictEqual(sle32(landscape, 22), -480);
  assert.strictEqual(landscape.length, 70 + 200 * 480);
});

test('rows are padded to 4 bytes for widths that are not a multiple of 16', () => {
  // 17 px * 2 bit = 34 bits -> 5 bytes -> padded to 8
  const a = encode({ ...solid(17, 3, 255, 255, 255), targetWidth: 17, targetHeight: 3 });
  assert.strictEqual(a.length, 70 + 8 * 3);
  // 5 px -> 10 bits -> 2 bytes -> padded to 4
  const b = encode({ ...solid(5, 2, 255, 255, 255), targetWidth: 5, targetHeight: 2 });
  assert.strictEqual(b.length, 70 + 4 * 2);
  // 16 px -> exactly 4 bytes
  const c = encode({ ...solid(16, 2, 255, 255, 255), targetWidth: 16, targetHeight: 2 });
  assert.strictEqual(c.length, 70 + 4 * 2);
  // padding bytes are zero and the 17th pixel is in byte 4
  assert.strictEqual(index(a, 16, 0), 3);
  assert.deepStrictEqual([...a.slice(70 + 5, 70 + 8)], [0, 0, 0]);
});

test('plain quantization maps black, white and grays to the expected indices', () => {
  const cases = [
    [0, 0], [40, 0], [85, 1], [100, 1], [128, 2], [170, 2], [200, 2], [215, 3], [255, 3],
  ];
  for (const [gray, expected] of cases) {
    const bmp = encode({ ...solid(4, 4, gray, gray, gray), targetWidth: 4, targetHeight: 4 });
    assert.strictEqual(index(bmp, 1, 1), expected, 'gray ' + gray);
  }
});

test('area averaging shrinks a checkerboard to its mean, not one of its pixels', () => {
  const w = 8, h = 8;
  const data = new Uint8ClampedArray(w * h * 4);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) data.set(((x + y) & 1 ? [255, 255, 255, 255] : [0, 0, 0, 255]), (y * w + x) * 4);
  const bmp = encode({ data, width: w, height: h, targetWidth: 2, targetHeight: 2 });
  assert.strictEqual(index(bmp, 0, 0), 2); // mean 127.5 -> nearest level 170
});

test('colour is converted to luminance (pure green is lighter than pure blue)', () => {
  const green = encode({ ...solid(2, 2, 0, 255, 0), targetWidth: 2, targetHeight: 2 });
  const blue = encode({ ...solid(2, 2, 0, 0, 255), targetWidth: 2, targetHeight: 2 });
  assert.strictEqual(index(green, 0, 0), 2); // lum ~150
  assert.strictEqual(index(blue, 0, 0), 0); // lum ~29
});

test('identical input gives identical output', () => {
  const opts = { ...solid(9, 7, 120, 30, 200), targetWidth: 6, targetHeight: 5 };
  assert.deepStrictEqual(encode(opts), encode(opts));
});
