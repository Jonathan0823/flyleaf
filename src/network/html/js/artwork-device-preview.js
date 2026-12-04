// Artwork page "Show on device" flow (no DOM): uploads the preview BMP, asks the File Transfer screen to draw it,
// then applies or cancels it. Loaded by the Artwork page as a script and by Node tests via require().
// request(method, url, body) must resolve to { status, text }; the page wraps fetch().
(function (root) {
  'use strict';

  var PREVIEW_NAME = 'sleep-preview.bmp';
  var PREVIEW_URL = '/api/artwork/preview';

  function form(fields) {
    var body = new URLSearchParams();
    for (var k in fields) body.append(k, fields[k]);
    return body;
  }

  function expectOk(res, what) {
    if (!res || res.status !== 200) {
      throw new Error(what + ' failed: ' + ((res && (res.text || res.status)) || 'no response'));
    }
    return res;
  }

  function previewAction(request, action, what) {
    return request('POST', PREVIEW_URL, form({ action: action })).then(function (res) {
      return expectOk(res, what);
    });
  }

  // Resolves the device's preview state: 'closed', 'drawing' or 'shown'. Back on the device closes it.
  function state(request) {
    return request('GET', PREVIEW_URL).then(function (res) {
      expectOk(res, 'Reading the device preview');
      var parsed;
      try {
        parsed = JSON.parse(res.text);
      } catch (e) {
        throw new Error('Reading the device preview failed: bad reply');
      }
      return parsed && typeof parsed.state === 'string' ? parsed.state : 'closed';
    });
  }

  // Uploads the preview file (the lock-screen image stays untouched); the device checks it before drawing.
  function show(bmp, request) {
    if (!bmp || !bmp.length) return Promise.reject(new Error('Nothing to show: convert an image first.'));
    var body = new FormData();
    body.append('file', new Blob([bmp], { type: 'image/bmp' }), PREVIEW_NAME);
    return request('POST', '/upload?path=' + encodeURIComponent('/') + '&overwrite=1', body)
      .then(function (res) {
        expectOk(res, 'Preview upload');
        return previewAction(request, 'show', 'Show on device');
      });
  }

  // The device replaces the lock-screen image with the shown preview in one step and closes the preview;
  // on any failure it leaves the lock-screen image alone.
  function apply(request) {
    return state(request).then(function (current) {
      if (current === 'closed') throw new Error('The preview is no longer shown on the device.');
      if (current === 'drawing') throw new Error('The device is still drawing the preview; try again in a moment.');
      return previewAction(request, 'apply', 'Apply');
    });
  }

  // The device deletes the preview file and redraws the File Transfer screen.
  function cancel(request) {
    return previewAction(request, 'close', 'Closing the preview');
  }

  var api = { show: show, apply: apply, cancel: cancel, state: state };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.ArtworkDevicePreview = api;
})(typeof self !== 'undefined' ? self : this);
