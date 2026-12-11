<script>
// Shared by the Tasks and Expenses pages: the JSON fetch wrapper and the small DOM helpers. Included just before
// each page's own script (scripts/build_html.py inlines it), so the page code can use window.Fl.
window.Fl = (function () {
  // Resolves { status, data, day, offset }: data is always an object (never null), day is the device's X-Device-Day
  // or '', offset its X-Device-Utc-Offset in seconds or null (both absent while the device clock is unset).
  function request(api, method, query, body) {
    var opts = { method: method, headers: {} };
    if (body !== undefined) {
      opts.headers['Content-Type'] = 'application/json';
      opts.body = JSON.stringify(body);
    }
    return fetch(api + (query || ''), opts).then(function (r) {
      return r.json().catch(function () { return {}; }).then(function (data) {
        var off = r.headers.get('X-Device-Utc-Offset');
        return {
          status: r.status, data: data || {}, day: r.headers.get('X-Device-Day') || '',
          offset: off !== null && /^-?\d+$/.test(off) ? Number(off) : null
        };
      });
    });
  }
  // The messages both pages share for a failed save, or '' when the page has to word it itself.
  function problem(res) {
    var e = res.data && res.data.error;
    if (res.status === 409 && e === 'stale') return 'Changed elsewhere meanwhile. Showing the latest.';
    if (res.status === 409 && e === 'no_clock') return 'Set the device clock first.';
    if (res.status === 403) return 'Written by newer firmware: read-only.';
    return '';
  }
  function el(tag, cls, text) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }
  function say(node, text, isError) {
    node.textContent = text || '';
    node.className = 'ledger-status' + (isError ? ' error' : '');
  }
  function nowSecs() { return Math.floor(Date.now() / 1000); }
  return { request: request, problem: problem, el: el, say: say, nowSecs: nowSecs };
})();
</script>
