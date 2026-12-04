// Run with: node --test test/artwork_encoder/*.test.js
// Seam under test: ArtworkDevicePreview show/apply/cancel/state against a fake request(method, url, body).
const test = require('node:test');
const assert = require('node:assert');
const preview = require('../../src/network/html/js/artwork-device-preview.js');

// Records every request. statuses maps "METHOD /path" (or "/path") to a status, 200 by default; GET
// /api/artwork/preview answers with the given device preview state.
function fakeRequest(statuses = {}, deviceState = 'shown') {
  const calls = [];
  const request = async (method, url, body) => {
    calls.push({ method, url, body });
    const path = url.split('?')[0];
    const status = statuses[method + ' ' + path] ?? statuses[path] ?? 200;
    if (status !== 200) return { status, text: 'device says no' };
    if (method === 'GET' && path === '/api/artwork/preview') return { status, text: JSON.stringify({ state: deviceState }) };
    return { status, text: 'OK' };
  };
  return { calls, request };
}

const fields = (body) => Object.fromEntries(body.entries());
const route = (c) => c.method + ' ' + c.url;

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

test('show reports the device rejecting the preview with its message', async () => {
  const { request } = fakeRequest({ 'POST /api/artwork/preview': 422 });
  await assert.rejects(preview.show(new Uint8Array([1]), request), /Show on device failed: device says no/);
});

test('show rejects without a converted image', async () => {
  const { calls, request } = fakeRequest();
  await assert.rejects(preview.show(null, request), /Nothing to show/);
  assert.strictEqual(calls.length, 0);
});

test('state reads the device preview state', async () => {
  for (const s of ['closed', 'drawing', 'shown']) {
    const { calls, request } = fakeRequest({}, s);
    assert.strictEqual(await preview.state(request), s);
    assert.deepStrictEqual(calls.map(route), ['GET /api/artwork/preview']);
  }
});

test('state reports an unreachable device', async () => {
  const { request } = fakeRequest({ 'GET /api/artwork/preview': 503 });
  await assert.rejects(preview.state(request), /Reading the device preview failed/);
});

test('apply checks the preview is shown, then asks the device to apply it in one request', async () => {
  const { calls, request } = fakeRequest();
  await preview.apply(request);
  assert.deepStrictEqual(calls.map(route), ['GET /api/artwork/preview', 'POST /api/artwork/preview']);
  assert.deepStrictEqual(fields(calls[1].body), { action: 'apply' });
  // The page never deletes or renames /sleep.bmp itself.
  assert.ok(calls.every((c) => !['/delete', '/rename', '/upload'].includes(c.url.split('?')[0])));
});

test('apply does nothing when the preview was closed on the device', async () => {
  const { calls, request } = fakeRequest({}, 'closed');
  await assert.rejects(preview.apply(request), /no longer shown/);
  assert.strictEqual(calls.length, 1);
});

test('apply waits while the device is still drawing', async () => {
  const { calls, request } = fakeRequest({}, 'drawing');
  await assert.rejects(preview.apply(request), /still drawing/);
  assert.strictEqual(calls.length, 1);
});

test('apply reports a device failure', async () => {
  const { request } = fakeRequest({ 'POST /api/artwork/preview': 500 });
  await assert.rejects(preview.apply(request), /Apply failed: device says no/);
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
