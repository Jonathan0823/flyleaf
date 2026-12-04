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


// Source of w x h with four quadrants at distinct palette levels, so a flipped or mirrored crop shows:
// TL black (0), TR dark gray (1), BL light gray (2), BR white (3).
const QUADRANT_GRAYS = [0, 85, 170, 255];
function quadrants(w, h) {
  const data = new Uint8ClampedArray(w * h * 4);
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const g = QUADRANT_GRAYS[(y < h / 2 ? 0 : 2) + (x < w / 2 ? 0 : 1)];
      data.set([g, g, g, 255], (y * w + x) * 4);
    }
  }
  return { data, width: w, height: h };
}

// Asserts every pixel of a 4x4 encode has the given palette level.
function assertAllLevel(bmp, level) {
  for (let y = 0; y < 4; y++) for (let x = 0; x < 4; x++) assert.strictEqual(index(bmp, x, y), level, `(${x}, ${y})`);
}

test('crop frame selects the requested source rectangle', () => {
  const src = quadrants(20, 20);
  const crop = (x, y) => encode({ ...src, targetWidth: 4, targetHeight: 4, frame: { mode: 'crop', x, y, w: 10, h: 10 } });
  // Each quadrant alone keeps its own level: a horizontal or vertical flip would pick another one.
  assertAllLevel(crop(0, 0), 0);
  assertAllLevel(crop(10, 0), 1);
  assertAllLevel(crop(0, 10), 2);
  assertAllLevel(crop(10, 10), 3);
  // Rectangle straddling both splits: each corner shows its own quadrant.
  const centre = crop(5, 5);
  assert.strictEqual(index(centre, 0, 0), 0);
  assert.strictEqual(index(centre, 3, 0), 1);
  assert.strictEqual(index(centre, 0, 3), 2);
  assert.strictEqual(index(centre, 3, 3), 3);
});

test('fit frame letterboxes with the chosen border and keeps aspect ratio', () => {
  // 20x10 black image into a 10x10 target: 10x5 image centred, 2.5 rows border above and below.
  const src = solid(20, 10, 0, 0, 0);
  const white = encode({ ...src, targetWidth: 10, targetHeight: 10, frame: { mode: 'fit', border: 'white' } });
  const black = encode({ ...src, targetWidth: 10, targetHeight: 10, frame: { mode: 'fit', border: 'black' } });
  for (let x = 0; x < 10; x++) {
    assert.strictEqual(index(white, x, 0), 3);
    assert.strictEqual(index(white, x, 9), 3);
    assert.strictEqual(index(white, x, 5), 0);
    assert.strictEqual(index(black, x, 0), 0);
    assert.strictEqual(index(black, x, 9), 0);
  }
  // Same image on white borders: border rows stay white where image is white and black border differs.
  const wsrc = solid(20, 10, 255, 255, 255);
  const wb = encode({ ...wsrc, targetWidth: 10, targetHeight: 10, frame: { mode: 'fit', border: 'black' } });
  assert.strictEqual(index(wb, 5, 0), 0);
  assert.strictEqual(index(wb, 5, 5), 3);
});

test('fit frame pillarboxes a tall image', () => {
  const bmp = encode({ ...solid(10, 20, 255, 255, 255), targetWidth: 10, targetHeight: 10, frame: { mode: 'fit', border: 'black' } });
  assert.strictEqual(index(bmp, 0, 5), 0);
  assert.strictEqual(index(bmp, 9, 5), 0);
  assert.strictEqual(index(bmp, 5, 5), 3);
});

test('no frame keeps the old whole-image behaviour', () => {
  const a = encode({ ...quadrants(20, 20), targetWidth: 4, targetHeight: 4 });
  const b = encode({ ...quadrants(20, 20), targetWidth: 4, targetHeight: 4, frame: { mode: 'crop', x: 0, y: 0, w: 20, h: 20 } });
  assert.deepStrictEqual(a, b);
});

// ---- D01.3: dither, brightness, contrast, invert ----
function meanLevel(bmp) {
  const w = sle32(bmp, 18), h = -sle32(bmp, 22);
  let sum = 0;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) sum += index(bmp, x, y) * 85;
  return sum / (w * h);
}
const enc = (src, o) => encode({ ...src, targetWidth: 32, targetHeight: 32, ...o });

test('dithered uniform mid-gray averages close to the source luminance', () => {
  for (const g of [100, 128, 200]) {
    const m = meanLevel(enc(solid(64, 64, g, g, g), { dither: true }));
    assert.ok(Math.abs(m - g) < 12, 'gray ' + g + ' averaged ' + m);
  }
});

test('plain (undithered) output stays at a single level for a uniform field', () => {
  const bmp = enc(solid(64, 64, 128, 128, 128), { dither: false });
  const seen = new Set();
  for (let y = 0; y < 32; y++) for (let x = 0; x < 32; x++) seen.add(index(bmp, x, y));
  assert.strictEqual(seen.size, 1);
});

test('dithering a mid-gray field uses more than one level', () => {
  const bmp = enc(solid(64, 64, 128, 128, 128), { dither: true });
  const seen = new Set();
  for (let y = 0; y < 32; y++) for (let x = 0; x < 32; x++) seen.add(index(bmp, x, y));
  assert.ok(seen.size > 1);
});

test('invert flips levels', () => {
  assert.strictEqual(index(enc(solid(8, 8, 0, 0, 0), { invert: true }), 3, 3), 3);
  assert.strictEqual(index(enc(solid(8, 8, 255, 255, 255), { invert: true }), 3, 3), 0);
});

test('brightness moves levels in the expected direction', () => {
  const src = solid(8, 8, 128, 128, 128);
  const base = meanLevel(enc(src, {}));
  assert.ok(meanLevel(enc(src, { brightness: 60 })) > base);
  assert.ok(meanLevel(enc(src, { brightness: -60 })) < base);
});

test('contrast pushes light grays lighter and dark grays darker', () => {
  const light = solid(8, 8, 200, 200, 200), dark = solid(8, 8, 65, 65, 65);
  assert.ok(meanLevel(enc(light, { contrast: 80 })) > meanLevel(enc(light, {})));
  assert.ok(meanLevel(enc(dark, { contrast: 80 })) < meanLevel(enc(dark, {})));
  assert.ok(meanLevel(enc(solid(8, 8, 230, 230, 230), { contrast: -80 })) < meanLevel(enc(solid(8, 8, 230, 230, 230), {})));
});

test('identical input with tone options gives identical output', () => {
  const src = solid(40, 30, 120, 90, 200);
  const o = { dither: true, brightness: 10, contrast: 20, invert: true };
  assert.deepStrictEqual(enc(src, o), enc(src, o));
});

test('zero adjustments and no dither keep the previous output', () => {
  const src = solid(8, 8, 170, 170, 170);
  assert.deepStrictEqual(enc(src, { brightness: 0, contrast: 0, invert: false, dither: false }), enc(src, {}));
});

// ---- D01.6: 1-bit mode, Floyd-Steinberg, sharpen, auto-levels, gamma ----
const bit = (bmp, x, y) => {
  const w = sle32(bmp, 18), rowBytes = Math.floor((w + 31) / 32) * 4;
  return (bmp[le32(bmp, 10) + y * rowBytes + (x >> 3)] >> (7 - (x % 8))) & 1;
};
const mean1 = (bmp) => {
  const w = sle32(bmp, 18), h = -sle32(bmp, 22);
  let s = 0;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) s += bit(bmp, x, y) * 255;
  return s / (w * h);
};
const lumRow = (src) => {
  const h = src.height, w = src.width, out = [];
  for (let x = 0; x < w; x++) out.push(src.data[((h >> 1) * w + x) * 4]);
  return out;
};
function stepEdge(w, h, lo, hi) {
  const data = new Uint8ClampedArray(w * h * 4);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) data.set(x < w / 2 ? [lo, lo, lo, 255] : [hi, hi, hi, 255], (y * w + x) * 4);
  return { data, width: w, height: h };
}

test('1-bit header: 62-byte header, 2-entry black/white palette, top-down', () => {
  const bmp = encode({ ...solid(40, 5, 255, 255, 255), targetWidth: 40, targetHeight: 5, bits: 1 });
  assert.strictEqual(le16(bmp, 28), 1);
  assert.strictEqual(le32(bmp, 10), 62);
  assert.strictEqual(le32(bmp, 14), 40);
  assert.strictEqual(sle32(bmp, 22), -5);
  assert.strictEqual(le32(bmp, 46), 2);
  assert.deepStrictEqual([...bmp.slice(54, 62)], [0, 0, 0, 0, 255, 255, 255, 0]);
  assert.strictEqual(le32(bmp, 34), 8 * 5); // 40 px -> 2 words per row
  assert.strictEqual(bmp.length, 62 + 40);
  assert.strictEqual(le32(bmp, 2), bmp.length);
});

test('1-bit rows are padded to 4 bytes for widths that are not a multiple of 32', () => {
  for (const [w, rb] of [[1, 4], [31, 4], [32, 4], [33, 8], [480, 60], [800, 100]]) {
    const bmp = encode({ ...solid(w, 2, 0, 0, 0), targetWidth: w, targetHeight: 2, bits: 1 });
    assert.strictEqual(bmp.length, 62 + rb * 2, 'width ' + w);
  }
});

test('1-bit maps black to index 0 and white to index 1, portrait and landscape', () => {
  for (const [tw, th] of [[480, 800], [800, 480]]) {
    const b = encode({ ...solid(8, 8, 0, 0, 0), targetWidth: tw, targetHeight: th, bits: 1 });
    const w = encode({ ...solid(8, 8, 255, 255, 255), targetWidth: tw, targetHeight: th, bits: 1 });
    assert.strictEqual(sle32(b, 18), tw);
    assert.strictEqual(sle32(b, 22), -th);
    assert.strictEqual(bit(b, tw - 1, th - 1), 0);
    assert.strictEqual(bit(w, tw - 1, th - 1), 1);
    assert.strictEqual(bit(w, 0, 0), 1);
  }
  const mid = encode({ ...solid(4, 4, 200, 200, 200), targetWidth: 4, targetHeight: 4, bits: 1 });
  assert.strictEqual(bit(mid, 1, 1), 1);
});

test('Floyd-Steinberg mid-gray averages close to the source in both modes', () => {
  for (const g of [64, 128, 200]) {
    const src = solid(64, 64, g, g, g);
    const m1 = mean1(enc(src, { bits: 1, dither: 'floyd' }));
    assert.ok(Math.abs(m1 - g) < 8, '1-bit ' + g + ' -> ' + m1);
    const m2 = meanLevel(enc(src, { bits: 2, dither: 'floyd' }));
    assert.ok(Math.abs(m2 - g) < 8, '2-bit ' + g + ' -> ' + m2);
  }
});

test('Atkinson and none remain available; dither true means Floyd-Steinberg', () => {
  const src = solid(64, 64, 128, 128, 128);
  const none = enc(src, { bits: 1, dither: 'none' });
  assert.ok(mean1(none) === 0 || mean1(none) === 255);
  assert.ok(Math.abs(mean1(enc(src, { bits: 1, dither: 'atkinson' })) - 128) < 40);
  assert.deepStrictEqual(enc(src, { bits: 1, dither: true }), enc(src, { bits: 1, dither: 'floyd' }));
});

test('sharpen increases contrast across a step edge', () => {
  const src = stepEdge(40, 8, 60, 120);
  const probe = (o) => {
    const bmp = encode({ ...src, targetWidth: 40, targetHeight: 8, bits: 2, ...o });
    return [index(bmp, 19, 4), index(bmp, 20, 4)];
  };
  const base = probe({}), sharp = probe({ sharpen: 3 });
  assert.ok(sharp[1] - sharp[0] > base[1] - base[0], base + ' vs ' + sharp);
  assert.deepStrictEqual(probe({ sharpen: 0 }), base);
});

test('auto-levels stretches a low-contrast input to the full range', () => {
  const src = stepEdge(40, 8, 135, 150);
  const e1 = (o) => encode({ ...src, targetWidth: 40, targetHeight: 8, bits: 1, ...o });
  const flat = e1({});
  assert.strictEqual(bit(flat, 2, 4), bit(flat, 38, 4)); // both on the same side of 128
  const lev = e1({ autoLevels: true });
  assert.strictEqual(bit(lev, 2, 4), 0);
  assert.strictEqual(bit(lev, 38, 4), 1);
});

test('gamma brightens above 1 and darkens below 1', () => {
  const src = solid(8, 8, 128, 128, 128);
  assert.ok(meanLevel(enc(src, { gamma: 1.8, dither: 'floyd' })) > meanLevel(enc(src, { dither: 'floyd' })) + 10);
  assert.ok(meanLevel(enc(src, { gamma: 0.6, dither: 'floyd' })) < meanLevel(enc(src, { dither: 'floyd' })) - 10);
});

test('linear-light downscale of a black/white checker is lighter than gamma-space', () => {
  const data = new Uint8ClampedArray(8 * 8 * 4);
  for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) { const g = (x + y) % 2 ? 255 : 0; data.set([g, g, g, 255], (y * 8 + x) * 4); }
  const o = { data, width: 8, height: 8, targetWidth: 2, targetHeight: 2 };
  const plain = meanLevel(encode(o)), lin = meanLevel(encode({ ...o, linearLight: true }));
  assert.ok(lin >= plain);
});

test('full-pipeline output is deterministic', () => {
  const src = solid(40, 30, 120, 90, 200);
  const o = { bits: 1, dither: 'floyd', sharpen: 1, autoLevels: true, gamma: 1.2, linearLight: true };
  assert.deepStrictEqual(enc(src, o), enc(src, o));
});
