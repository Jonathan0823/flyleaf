// Pure artwork encoder (no DOM): RGBA pixels in, firmware-ready 1 or 2 bpp BMP bytes out.
// Loaded by the Artwork page as a script and by Node tests via require().
(function (root) {
  'use strict';

    
  // Luminance (0-255) of the source rectangle (rx, ry, rw, rh) of an sw-wide RGBA image,
  // alpha composited over white.
  function toLuminance(data, sw, rx, ry, rw, rh) {
    var lum = new Float32Array(rw * rh);
    for (var y = 0; y < rh; y++) {
      for (var x = 0; x < rw; x++) {
        var s = ((ry + y) * sw + rx + x) * 4;
        var a = data[s + 3] / 255;
        var r = data[s] * a + 255 * (1 - a);
        var g = data[s + 1] * a + 255 * (1 - a);
        var b = data[s + 2] * a + 255 * (1 - a);
        lum[y * rw + x] = (77 * r + 150 * g + 29 * b) / 256;
      }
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

  function clamp255(v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

  // Palette index of the nearest of n evenly spaced levels (n = 2: 0/255, n = 4: 0/85/170/255).
  function quantize(lum, n) {
    var q = Math.round(lum / (255 / (n - 1)));
    return q < 0 ? 0 : q > n - 1 ? n - 1 : q;
  }

  // Brightness/contrast (-100..100 each) then optional invert, clamped to 0-255.
  function adjust(lum, o) {
    var b = o.brightness || 0, c = o.contrast || 0, inv = !!o.invert;
    if (!b && !c && !inv) return;
    var k = c >= 0 ? 1 + c / 25 : 1 + c / 100; // +100 -> 5x, -100 -> flat
    for (var i = 0; i < lum.length; i++) {
      var v = clamp255((lum[i] - 128) * k + 128 + b * 2.55);
      lum[i] = inv ? 255 - v : v;
    }
  }

  // Stretch the histogram so the 0.5% / 99.5% percentiles map to 0 / 255.
  function autoLevels(lum) {
    var hist = new Uint32Array(256), i;
    for (i = 0; i < lum.length; i++) hist[Math.round(clamp255(lum[i]))]++;
    var cut = lum.length * 0.005, acc = 0, lo = 0, hi = 255;
    for (i = 0; i < 256; i++) { acc += hist[i]; if (acc > cut) { lo = i; break; } }
    acc = 0;
    for (i = 255; i >= 0; i--) { acc += hist[i]; if (acc > cut) { hi = i; break; } }
    if (hi - lo < 8) return; // (nearly) flat: nothing sensible to stretch
    var k = 255 / (hi - lo);
    for (i = 0; i < lum.length; i++) lum[i] = clamp255((lum[i] - lo) * k);
  }

  // Gamma > 1 brightens midtones, < 1 darkens them.
  function applyGamma(lum, gamma) {
    if (!gamma || gamma === 1) return;
    var inv = 1 / gamma;
    for (var i = 0; i < lum.length; i++) lum[i] = 255 * Math.pow(clamp255(lum[i]) / 255, inv);
  }

  function toLinear(lum) {
    for (var i = 0; i < lum.length; i++) lum[i] = 255 * Math.pow(clamp255(lum[i]) / 255, 2.2);
  }
  function fromLinear(lum) {
    for (var i = 0; i < lum.length; i++) lum[i] = 255 * Math.pow(clamp255(lum[i]) / 255, 1 / 2.2);
  }

  // Unsharp mask: v + amount * (v - blur3x3(v)), edges clamped, result clamped to 0-255.
  function sharpen(lum, w, h, amount) {
    if (!(amount > 0)) return;
    var tmp = new Float32Array(w * h), x, y, p;
    for (y = 0; y < h; y++) {
      for (x = 0; x < w; x++) {
        p = y * w + x;
        tmp[p] = (lum[x > 0 ? p - 1 : p] + 2 * lum[p] + lum[x + 1 < w ? p + 1 : p]) / 4;
      }
    }
    for (y = 0; y < h; y++) {
      for (x = 0; x < w; x++) {
        p = y * w + x;
        var blur = (tmp[y > 0 ? p - w : p] + 2 * tmp[p] + tmp[y + 1 < h ? p + w : p]) / 4;
        lum[p] = clamp255(lum[p] + amount * (lum[p] - blur));
      }
    }
  }

  // Error diffusion in place; returns palette indexes. kind: 'floyd' (serpentine) or 'atkinson'.
  function diffuse(lum, w, h, n, kind) {
    var idx = new Uint8Array(w * h), step = 255 / (n - 1);
    for (var y = 0; y < h; y++) {
      var rev = kind === 'floyd' && (y & 1) === 1;
      for (var i = 0; i < w; i++) {
        var x = rev ? w - 1 - i : i, p = y * w + x, d = rev ? -1 : 1;
        var old = lum[p], q = quantize(old, n), e = old - q * step;
        idx[p] = q;
        var xn = x + d, hasNext = xn >= 0 && xn < w, hasPrev = x - d >= 0 && x - d < w;
        if (kind === 'floyd') {
          if (hasNext) lum[p + d] += e * 7 / 16;
          if (y + 1 < h) {
            if (hasPrev) lum[p + w - d] += e * 3 / 16;
            lum[p + w] += e * 5 / 16;
            if (hasNext) lum[p + w + d] += e / 16;
          }
        } else {
          e /= 8;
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
    }
    return idx;
  }

  function resizeLinear(src, sw, sh, dw, dh) {
    var lin = Float32Array.from(src);
    toLinear(lin);
    var out = resizeArea(lin, sw, sh, dw, dh);
    fromLinear(out);
    return out;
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
  function frameLuminance(opts, tw, th, linear) {
    var res = linear ? resizeLinear : resizeArea;
    var sw = opts.width, sh = opts.height;
    var frame = opts.frame;
    if (!frame) return res(toLuminance(opts.data, sw, 0, 0, sw, sh), sw, sh, tw, th);
    var x, y;
    if (frame.mode === 'fit') {
      var scale = Math.min(tw / sw, th / sh);
      var dw = Math.max(1, Math.min(tw, Math.round(sw * scale)));
      var dh = Math.max(1, Math.min(th, Math.round(sh * scale)));
      var inner = res(toLuminance(opts.data, sw, 0, 0, sw, sh), sw, sh, dw, dh);
      var out = new Float32Array(tw * th).fill(frame.border === 'black' ? 0 : 255);
      var ox = Math.floor((tw - dw) / 2), oy = Math.floor((th - dh) / 2);
      for (y = 0; y < dh; y++) for (x = 0; x < dw; x++) out[(oy + y) * tw + ox + x] = inner[y * dw + x];
      return out;
    }
    var cx = Math.max(0, Math.min(sw - 1, Math.round(frame.x)));
    var cy = Math.max(0, Math.min(sh - 1, Math.round(frame.y)));
    var cw = Math.max(1, Math.min(sw - cx, Math.round(frame.w)));
    var ch = Math.max(1, Math.min(sh - cy, Math.round(frame.h)));
    // Only the selected rectangle is converted, so no full-image plane is built in crop mode.
    return res(toLuminance(opts.data, sw, cx, cy, cw, ch), cw, ch, tw, th);
  }

  // opts: { data: RGBA bytes, width, height, targetWidth, targetHeight, frame?,
  //   bits?: 1 | 2 (default 2),
  //   dither?: 'floyd' | 'atkinson' | 'none' | bool (true = 'floyd', false/absent = none),
  //   sharpen?: unsharp amount, 0 = off (default 0), autoLevels?: bool, gamma?: 0.5-2 (default 1),
  //   linearLight?: bool (average the downscale in linear light),
  //   brightness?: -100..100, contrast?: -100..100, invert?: bool }
  // Pipeline: luminance, resize, sharpen, auto-levels, gamma, brightness/contrast/invert, dither.
  function encode(opts) {
    var tw = opts.targetWidth, th = opts.targetHeight;
    var bits = opts.bits === 1 ? 1 : 2, n = 1 << bits;
    var kind = opts.dither === true ? 'floyd' : opts.dither;
    var lum = frameLuminance(opts, tw, th, !!opts.linearLight);
    sharpen(lum, tw, th, opts.sharpen);
    if (opts.autoLevels) autoLevels(lum);
    applyGamma(lum, opts.gamma);
    adjust(lum, opts);
    var idx = kind === 'floyd' || kind === 'atkinson' ? diffuse(lum, tw, th, n, kind) : null;
    var rowBytes = Math.floor((tw * bits + 31) / 32) * 4;
    var imageSize = rowBytes * th;
    var headerSize = 54 + n * 4;
    var bmp = new Uint8Array(headerSize + imageSize);
    bmp[0] = 0x42;
    bmp[1] = 0x4d;
    put32(bmp, 2, bmp.length);
    put32(bmp, 10, headerSize);
    put32(bmp, 14, 40);
    put32(bmp, 18, tw);
    put32(bmp, 22, -th); // negative height: top-down rows
    bmp[26] = 1; // planes
    bmp[28] = bits; // bits per pixel
    put32(bmp, 34, imageSize);
    put32(bmp, 38, 2835);
    put32(bmp, 42, 2835);
    put32(bmp, 46, n);
    put32(bmp, 50, n);
    for (var p = 0; p < n; p++) {
      var g = Math.round(p * 255 / (n - 1));
      bmp[54 + p * 4] = g;
      bmp[55 + p * 4] = g;
      bmp[56 + p * 4] = g;
    }
    var perByte = 8 / bits;
    for (var y = 0; y < th; y++) {
      for (var x = 0; x < tw; x++) {
        var q = idx ? idx[y * tw + x] : quantize(lum[y * tw + x], n);
        bmp[headerSize + y * rowBytes + Math.floor(x / perByte)] |= q << (8 - bits - (x % perByte) * bits);
      }
    }
    return bmp;
  }

  var api = { encode: encode };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.ArtworkEncoder = api;
})(typeof self !== 'undefined' ? self : this);
