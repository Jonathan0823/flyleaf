// Artwork page "Show on device" flow (no DOM): uploads the preview BMP, asks the File Transfer screen to draw it,
// then applies or cancels it. Loaded by the Artwork page as a script and by Node tests via require().
// request(method, url, body) must resolve to { status, text }; the page wraps fetch().
(function (root) {
  'use strict';

  var PREVIEW_NAME = 'sleep-preview.bmp';
  var PREVIEW_PATH = '/' + PREVIEW_NAME;
  var SLEEP_NAME = 'sleep.bmp';
  var SLEEP_PATH = '/' + SLEEP_NAME;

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

  function previewAction(request, action) {
    return request('POST', '/api/artwork/preview', form({ action: action })).then(function (res) {
      return expectOk(res, action === 'show' ? 'Show on device' : 'Closing the preview');
    });
  }

  // Uploads the preview file (the lock-screen image stays untouched) and asks the device to draw it.
  function show(bmp, request) {
    if (!bmp || !bmp.length) return Promise.reject(new Error('Nothing to show: convert an image first.'));
    var body = new FormData();
    body.append('file', new Blob([bmp], { type: 'image/bmp' }), PREVIEW_NAME);
    return request('POST', '/upload?path=' + encodeURIComponent('/') + '&overwrite=1', body)
      .then(function (res) {
        expectOk(res, 'Preview upload');
        return previewAction(request, 'show');
      });
  }

  // Makes the preview the lock-screen image, then returns the device to the File Transfer screen.
  // /rename refuses an existing target, so the old image is deleted first; a missing one is fine.
  function apply(request) {
    return request('POST', '/delete', form({ path: SLEEP_PATH }))
      .then(function () {
        return request('POST', '/rename', form({ path: PREVIEW_PATH, name: SLEEP_NAME }));
      })
      .then(function (res) {
        expectOk(res, 'Apply');
        return previewAction(request, 'close');
      });
  }

  // The device deletes the preview file and redraws the File Transfer screen.
  function cancel(request) {
    return previewAction(request, 'close');
  }

  var api = { show: show, apply: apply, cancel: cancel, PREVIEW_PATH: PREVIEW_PATH, SLEEP_PATH: SLEEP_PATH };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.ArtworkDevicePreview = api;
})(typeof self !== 'undefined' ? self : this);
