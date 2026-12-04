// Pure 1/2 bpp BMP decoder (no DOM): firmware BMP bytes in, RGBA pixels out.
// Loaded by the Artwork page as a script and by Node tests via require().
(function (root) {
  'use strict';

  function u16(b, o) { return b[o] | (b[o + 1] << 8); }
  function u32(b, o) { return (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0; }

  // Returns { width, height, rgba: Uint8ClampedArray } with rows top-down.
  function decode(bytes) {
    if (!bytes || bytes.length < 54 || bytes[0] !== 0x42 || bytes[1] !== 0x4d) throw new Error('Not a BMP file');
    var dib = u32(bytes, 14);
    var width = u32(bytes, 18) | 0;
    var rawH = u32(bytes, 22) | 0;
    if (dib < 40 || u16(bytes, 26) !== 1 || width <= 0 || rawH === 0) throw new Error('Unsupported BMP header');
    var bpp = u16(bytes, 28);
    if ((bpp !== 1 && bpp !== 2) || u32(bytes, 30) !== 0) throw new Error('Not a 1 or 2 bpp BMP');
    var n = 1 << bpp;
    var height = Math.abs(rawH);
    var topDown = rawH < 0;
    var offset = u32(bytes, 10);
    var palStart = 14 + dib;
    var colors = u32(bytes, 46) || n;
    if (colors > n) colors = n;
    if (palStart + colors * 4 > bytes.length) throw new Error('Truncated BMP palette');
    var rowBytes = Math.floor((width * bpp + 31) / 32) * 4;
    if (offset + rowBytes * height > bytes.length) throw new Error('Truncated BMP pixel data');

    var pal = [];
    for (var p = 0; p < n; p++) {
      if (p < colors) {
        var o = palStart + p * 4; // BGRA
        pal.push([bytes[o + 2], bytes[o + 1], bytes[o]]);
      } else {
        var g = Math.round(p * 255 / (n - 1));
        pal.push([g, g, g]);
      }
    }
    var rgba = new Uint8ClampedArray(width * height * 4);
    for (var y = 0; y < height; y++) {
      var srcRow = topDown ? y : height - 1 - y;
      for (var x = 0; x < width; x++) {
        var per = 8 / bpp;
        var idx = (bytes[offset + srcRow * rowBytes + Math.floor(x / per)] >> (8 - bpp - (x % per) * bpp)) & (n - 1);
        var d = (y * width + x) * 4;
        rgba[d] = pal[idx][0];
        rgba[d + 1] = pal[idx][1];
        rgba[d + 2] = pal[idx][2];
        rgba[d + 3] = 255;
      }
    }
    return { width: width, height: height, rgba: rgba };
  }

  var api = { decode: decode };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.ArtworkDecoder = api;
})(typeof self !== 'undefined' ? self : this);
