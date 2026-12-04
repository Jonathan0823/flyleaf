// Run with: node --test test/artwork_encoder/*.test.js
// Seam under test: ArtworkDevicePreview show/apply/cancel against a fake request(method, url, body).
const test = require('node:test');
const assert = require('node:assert');
const preview = require('../../src/network/html/js/artwork-device-preview.js');

// Records every request and answers from the given status map (url path -> status), 200 by default.
function fakeRequest(statuses = {}) {
  const calls = [];
  const request = async (method, url, body) => {
    calls.push({ method, url, body });
    const path = url.split('?')[0];
    const status = statuses[path] ?? 200;
    return { status, text: status === 200 ? 'OK' : 'nope' };
  };
  return { calls, request };
}

const fields = (body) => Object.fromEntries(body.entries());

test('show uploads the preview file, not the lock-screen image, then flags the device', async () => {
  const { calls, request } = fakeRequest();
  await preview.show(new Uint8Array([66, 77, 1, 2]), request);
  assert.strictEqual(calls.length, 2);
  assert.strictEqual(calls[0].method, 'POST');
  assert.strictEqual(calls[0].url, '/upload?path=%2F&overwrite=1');
  const file = calls[0].body.get('file');
  assert.strictEqual(file.name, 'sleep-preview.bmp');
  assert.deepStrictEqual(new Uint8Array(await file.arrayBuffer()), new Uint8Array([66, 77, 1, 2]));
  assert.strictEqual(calls[1].url, '/api/artwork/preview');
  assert.deepStrictEqual(fields(calls[1].body), { action: 'show' });
});

test('show does not flag the device when the upload fails', async () => {
  const { calls, request } = fakeRequest({ '/upload': 500 });
  await assert.rejects(preview.show(new Uint8Array([1]), request), /Preview upload failed/);
  assert.strictEqual(calls.length, 1);
});

test('show rejects without a converted image', async () => {
  const { calls, request } = fakeRequest();
  await assert.rejects(preview.show(null, request), /Nothing to show/);
  assert.strictEqual(calls.length, 0);
});

test('apply replaces /sleep.bmp with the preview and closes the device preview', async () => {
  const { calls, request } = fakeRequest();
  await preview.apply(request);
  assert.deepStrictEqual(calls.map((c) => c.url), ['/delete', '/rename', '/api/artwork/preview']);
  assert.deepStrictEqual(fields(calls[0].body), { path: '/sleep.bmp' });
  assert.deepStrictEqual(fields(calls[1].body), { path: '/sleep-preview.bmp', name: 'sleep.bmp' });
  assert.deepStrictEqual(fields(calls[2].body), { action: 'close' });
});

test('apply works when there is no lock-screen image yet', async () => {
  const { calls, request } = fakeRequest({ '/delete': 500 });
  await preview.apply(request);
  assert.strictEqual(calls[1].url, '/rename');
  assert.strictEqual(calls.length, 3);
});

test('apply keeps the device preview open when the rename fails', async () => {
  const { calls, request } = fakeRequest({ '/rename': 409 });
  await assert.rejects(preview.apply(request), /Apply failed/);
  assert.deepStrictEqual(calls.map((c) => c.url), ['/delete', '/rename']);
});

test('cancel asks the device to close the preview (it deletes the file)', async () => {
  const { calls, request } = fakeRequest();
  await preview.cancel(request);
  assert.strictEqual(calls.length, 1);
  assert.strictEqual(calls[0].url, '/api/artwork/preview');
  assert.deepStrictEqual(fields(calls[0].body), { action: 'close' });
});

test('cancel reports a device error', async () => {
  const { request } = fakeRequest({ '/api/artwork/preview': 400 });
  await assert.rejects(preview.cancel(request), /Closing the preview failed/);
});
