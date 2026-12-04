// Pure artwork encoder (no DOM): RGBA pixels in, firmware-ready 2 bpp BMP bytes out.
// Loaded by the Artwork page as a script and by Node tests via require().
(function (root) {
  'use strict';

  var LEVELS = [0, 85, 170, 255];
  var HEADER_SIZE = 70; // 14 file header + 40 BITMAPINFOHEADER + 4 * 4 palette

  // Luminance (0-255) of each source pixel, alpha composited over white.
  function toLuminance(data, count) {
    var lum = new Float32Array(count);
    for (var i = 0; i < count; i++) {
      var a = data[i * 4 + 3] / 255;
      var r = data[i * 4] * a + 255 * (1 - a);
      var g = data[i * 4 + 1] * a + 255 * (1 - a);
      var b = data[i * 4 + 2] * a + 255 * (1 - a);
      lum[i] = (77 * r + 150 * g + 29 * b) / 256;
    }
    return lum;
  }

  // Area-averaging resize of one channel (separable box filter with fractional edge weights).
  function resizeArea(src, sw, sh, dw, dh) {
    var tmp = new Float32Array(dw * sh);
    var xs = sw / dw;
    var x, y, i;
    for (x = 0; x < dw; x++) {
      var x0 = x * xs, x1 = (x + 1) * xs;
      var first = Math.floor(x0), last = Math.min(sw, Math.ceil(x1));
      for (y = 0; y < sh; y++) {
        var sum = 0, wsum = 0;
        for (i = first; i < last; i++) {
          var w = Math.min(x1, i + 1) - Math.max(x0, i);
          sum += src[y * sw + i] * w;
          wsum += w;
        }
        tmp[y * dw + x] = sum / wsum;
      }
    }
    var out = new Float32Array(dw * dh);
    var ys = sh / dh;
    for (y = 0; y < dh; y++) {
      var y0 = y * ys, y1 = (y + 1) * ys;
      var f = Math.floor(y0), l = Math.min(sh, Math.ceil(y1));
      for (x = 0; x < dw; x++) {
        var s = 0, ws = 0;
        for (i = f; i < l; i++) {
          var wy = Math.min(y1, i + 1) - Math.max(y0, i);
          s += tmp[i * dw + x] * wy;
          ws += wy;
        }
        out[y * dw + x] = s / ws;
      }
    }
    return out;
  }

  // Nearest of the four levels 0, 85, 170, 255; returns its palette index.
  function quantize(lum) {
    var q = Math.round(lum / 85);
    return q < 0 ? 0 : q > 3 ? 3 : q;
  }

  // Brightness/contrast (-100..100 each) then optional invert, clamped to 0-255.
  function adjust(lum, o) {
    var b = o.brightness || 0, c = o.contrast || 0, inv = !!o.invert;
    if (!b && !c && !inv) return;
    var k = c >= 0 ? 1 + c / 25 : 1 + c / 100; // +100 -> 5x, -100 -> flat
    for (var i = 0; i < lum.length; i++) {
      var v = (lum[i] - 128) * k + 128 + b * 2.55;
      v = v < 0 ? 0 : v > 255 ? 255 : v;
      lum[i] = inv ? 255 - v : v;
    }
  }

  // Atkinson dithering (1/8 of the error to six neighbours), in place; returns palette indexes.
  function atkinson(lum, w, h) {
    var idx = new Uint8Array(w * h);
    for (var y = 0; y < h; y++) {
      for (var x = 0; x < w; x++) {
        var p = y * w + x, old = lum[p], q = quantize(old), e = (old - q * 85) / 8;
        idx[p] = q;
        if (x + 1 < w) lum[p + 1] += e;
        if (x + 2 < w) lum[p + 2] += e;
        if (y + 1 < h) {
          if (x > 0) lum[p + w - 1] += e;
          lum[p + w] += e;
          if (x + 1 < w) lum[p + w + 1] += e;
        }
        if (y + 2 < h) lum[p + 2 * w] += e;
      }
    }
    return idx;
  }

  function put32(b, o, v) {
    b[o] = v & 255;
    b[o + 1] = (v >>> 8) & 255;
    b[o + 2] = (v >>> 16) & 255;
    b[o + 3] = (v >>> 24) & 255;
  }

  // Luminance plane (tw x th) for the requested framing of the source.
  // frame: { mode: 'crop', x, y, w, h } source rectangle (clamped to the image), or
  //        { mode: 'fit', border: 'white' | 'black' } whole image, aspect kept, bordered.
  // No frame: whole image stretched to the target (legacy behaviour).
  function frameLuminance(opts, tw, th) {
    var sw = opts.width, sh = opts.height;
    var full = toLuminance(opts.data, sw * sh);
    var frame = opts.frame;
    if (!frame) return resizeArea(full, sw, sh, tw, th);
    var x, y;
    if (frame.mode === 'fit') {
      var scale = Math.min(tw / sw, th / sh);
      var dw = Math.max(1, Math.min(tw, Math.round(sw * scale)));
      var dh = Math.max(1, Math.min(th, Math.round(sh * scale)));
      var inner = resizeArea(full, sw, sh, dw, dh);
      var out = new Float32Array(tw * th).fill(frame.border === 'black' ? 0 : 255);
      var ox = Math.floor((tw - dw) / 2), oy = Math.floor((th - dh) / 2);
      for (y = 0; y < dh; y++) for (x = 0; x < dw; x++) out[(oy + y) * tw + ox + x] = inner[y * dw + x];
      return out;
    }
    var cx = Math.max(0, Math.min(sw - 1, Math.round(frame.x)));
    var cy = Math.max(0, Math.min(sh - 1, Math.round(frame.y)));
    var cw = Math.max(1, Math.min(sw - cx, Math.round(frame.w)));
    var ch = Math.max(1, Math.min(sh - cy, Math.round(frame.h)));
    var sub = new Float32Array(cw * ch);
    for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) sub[y * cw + x] = full[(cy + y) * sw + cx + x];
    return resizeArea(sub, cw, ch, tw, th);
  }

  // opts: { data: RGBA bytes, width, height, targetWidth, targetHeight, frame?,
  //          dither?: bool (Atkinson), brightness?: -100..100, contrast?: -100..100, invert?: bool }
  function encode(opts) {
    var tw = opts.targetWidth, th = opts.targetHeight;
    var lum = frameLuminance(opts, tw, th);
    adjust(lum, opts);
    var idx = opts.dither ? atkinson(lum, tw, th) : null;
    var rowBytes = Math.floor((tw * 2 + 31) / 32) * 4;
    var imageSize = rowBytes * th;
    var bmp = new Uint8Array(HEADER_SIZE + imageSize);
    bmp[0] = 0x42;
    bmp[1] = 0x4d;
    put32(bmp, 2, bmp.length);
    put32(bmp, 10, HEADER_SIZE);
    put32(bmp, 14, 40);
    put32(bmp, 18, tw);
    put32(bmp, 22, -th); // negative height: top-down rows
    bmp[26] = 1; // planes
    bmp[28] = 2; // bits per pixel
    put32(bmp, 34, imageSize);
    put32(bmp, 38, 2835);
    put32(bmp, 42, 2835);
    put32(bmp, 46, 4);
    put32(bmp, 50, 4);
    for (var p = 0; p < 4; p++) {
      var g = LEVELS[p];
      bmp[54 + p * 4] = g;
      bmp[55 + p * 4] = g;
      bmp[56 + p * 4] = g;
    }
    for (var y = 0; y < th; y++) {
      for (var x = 0; x < tw; x++) {
        bmp[HEADER_SIZE + y * rowBytes + (x >> 2)] |= (idx ? idx[y * tw + x] : quantize(lum[y * tw + x])) << (6 - (x & 3) * 2);
      }
    }
    return bmp;
  }

  var api = { encode: encode };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.ArtworkEncoder = api;
})(typeof self !== 'undefined' ? self : this);
