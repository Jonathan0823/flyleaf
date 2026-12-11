// PROTOTYPE for #144: throwaway. Mock data in memory; the Summary maths mirrors src/expenses/ExpenseSummary.h.
(function () {
  const q = new URLSearchParams(location.search);
  const variant = '1';
  document.documentElement.className = q.get('theme') === 'dark' ? 'dark' : 'light';
  addEventListener('keydown', (e) => {
    if (e.target.closest && e.target.closest('input,textarea,select,[contenteditable]')) return;
    if (e.key === 'ArrowLeft' || e.key === 'ArrowRight') parent.postMessage({ protoKey: e.key }, '*');
  });

  // ---------- mock data ----------
  const TODAY = '2026-12-11';
  let categories = ['Food', 'Transport', 'Shopping', 'Bills', 'Health', 'Fun', 'Coffee', 'Other'];
  let seq = 1;
  const expenses = [];
  function add(day, amount, cat, note) { expenses.push({ id: 'e' + seq++, day, amount, cat, note: note || '' }); }
  const notes = { Food: ['Nasi padang', 'Groceries', 'Bakso', 'Lunch with team', 'Martabak'], Transport: ['Gojek', 'KRL', 'Fuel', 'Parking'],
    Shopping: ['Shoes', 'Tokopedia order', 'Books'], Bills: ['Electricity', 'Internet', 'Phone credit'], Health: ['Pharmacy', 'Clinic'],
    Fun: ['Cinema', 'Steam sale', 'Concert'], Coffee: ['Kopi susu', 'Latte'], Other: ['Gift', 'Donation'] };
  let r = 7; const rnd = () => (r = (r * 16807) % 2147483647) / 2147483647;
  function fill(yy, mm, lastDay) {
    for (let d = 1; d <= lastDay; d++) {
      const n = Math.floor(rnd() * 4);
      for (let i = 0; i < n; i++) {
        const cat = categories[Math.floor(rnd() * rnd() * categories.length)];
        const base = { Food: 45000, Transport: 25000, Shopping: 180000, Bills: 250000, Health: 90000, Fun: 120000, Coffee: 28000, Other: 60000 }[cat];
        const amount = Math.round((base * (0.5 + rnd() * 1.5)) / 1000) * 1000;
        const ns = notes[cat];
        add(yy + '-' + pad(mm) + '-' + pad(d), amount, cat, rnd() < 0.8 ? ns[Math.floor(rnd() * ns.length)] : '');
      }
    }
  }
  for (let mm = 1; mm <= 10; mm++) fill(2026, mm, monthLength(2026, mm)); fill(2026, 11, 30); fill(2026, 12, 11); add('2026-12-07', 1250000, 'Bills', 'Rent share');

  // ---------- helpers ----------
  function pad(n) { return (n < 10 ? '0' : '') + n; }
  function rupiah(n) { return (n < 0 ? '-Rp ' : 'Rp ') + String(Math.abs(n)).replace(/\B(?=(\d{3})+(?!\d))/g, '.'); }
  // Mirrors expenses::shortAmount (src/expenses/ExpenseCalendar.cpp) with "M" in place of "jt": thousands cut down, millions to 0.1.
  function short(n) { if (n <= 0) return ''; if (n < 1000) return String(n); if (n < 1e6) return Math.floor(n / 1000) + 'k'; const t = Math.floor((n + 50000) / 100000); return Math.floor(t / 10) + '.' + (t % 10) + 'M'; }
  const MONTHS = ['January','February','March','April','May','June','July','August','September','October','November','December'];
  const WD = ['Sun','Mon','Tue','Wed','Thu','Fri','Sat'];
  function monthLength(yy, mm) { return new Date(yy, mm, 0).getDate(); }
  function dayLabel(s) {
    if (s === TODAY) return 'Today';
    if (s === '2026-12-10') return 'Yesterday';
    const d = new Date(+s.slice(0, 4), +s.slice(5, 7) - 1, +s.slice(8));
    return WD[d.getDay()] + ' ' + d.getDate() + ' ' + MONTHS[d.getMonth()].slice(0, 3);
  }
  const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));

  let y = 2026, m = 12;
  function shift(delta) {
    let mm = m + delta, yy = y;
    while (mm < 1) { mm += 12; yy--; } while (mm > 12) { mm -= 12; yy++; }
    if (yy * 12 + mm > 2026 * 12 + 12) return;
    y = yy; m = mm; render();
  }
  const isNow = () => y === 2026 && m === 12;
  const monthItems = (yy, mm) => expenses.filter((e) => e.day.startsWith(yy + '-' + pad(mm)));

  // Mirrors expenses::daysElapsed / perDay / percentOfLast / sharePercent.
  function summary() {
    const items = monthItems(y, m);
    const prev = m === 1 ? monthItems(y - 1, 12) : monthItems(y, m - 1);
    const total = items.reduce((s, e) => s + e.amount, 0);
    const last = prev.reduce((s, e) => s + e.amount, 0);
    const len = monthLength(y, m);
    const days = isNow() ? +TODAY.slice(8) : len;
    const per = days <= 0 ? 0 : Math.floor(total / days);
    const pct = last <= 0 ? -1 : Math.floor((total * 100 + Math.floor(last / 2)) / last);
    const daily = new Array(len).fill(0);
    items.forEach((e) => { daily[+e.day.slice(8) - 1] += e.amount; });
    let big = 0; daily.forEach((v, i) => { if (v > daily[big]) big = i; });
    const map = {};
    items.forEach((e) => { map[e.cat] = (map[e.cat] || 0) + e.amount; });
    const cats = Object.keys(map).map((k) => ({ name: k, amount: map[k], share: total <= 0 ? 0 : Math.floor((map[k] * 100 + Math.floor(total / 2)) / total) }))
      .sort((a, b) => b.amount - a.amount || (a.name < b.name ? -1 : 1));
    const prevName = MONTHS[(m + 10) % 12];
    return { items, total, last, len, days, per, pct, daily, big, bigAmt: daily[big] || 0, cats, prevName, count: items.length };
  }
  const monthName = () => MONTHS[m - 1] + ' ' + y;
  function arrows(cls) {
    return '<button class="btn arrow ' + (cls || '') + '" data-shift="-1" aria-label="Previous month">‹</button>' +
      '<strong>' + monthName() + '</strong>' +
      '<button class="btn arrow ' + (cls || '') + '" data-shift="1" aria-label="Next month"' + (isNow() ? ' disabled' : '') + '>›</button>';
  }
  function eachDay(s) {
    const top = Math.max(...s.daily, 1);
    const todayIdx = isNow() ? +TODAY.slice(8) - 1 : -1;
    let bars = '', labels = '';
    s.daily.forEach((v, i) => {
      const cls = i === todayIdx ? ' today' : (todayIdx >= 0 && i > todayIdx ? ' future' : '');
      bars += '<div class="d' + cls + '" title="' + (i + 1) + ': ' + rupiah(v) + '"><i style="height:' + (v ? Math.max(2, (v * 100) / top) : 0) + '%"></i></div>';
      labels += '<span>' + ((i + 1) === 1 || (i + 1) % 5 === 0 ? i + 1 : '') + '</span>';
    });
    return '<div class="days">' + bars + '</div><div class="daylabels">' + labels + '</div>';
  }
  function pctText(s) { return s.pct < 0 ? 'No ' + s.prevName + ' to compare' : s.pct + '% of ' + s.prevName; }
  const byDay = (items) => {
    const g = {};
    items.slice().sort((a, b) => (a.day < b.day ? 1 : a.day > b.day ? -1 : 0)).forEach((e) => { (g[e.day] = g[e.day] || []).push(e); });
    return g;
  };
  const catOptions = (sel) => categories.map((c) => '<option' + (c === sel ? ' selected' : '') + '>' + esc(c) + '</option>').join('');
  const bigLabel = (s) => dayLabel(y + '-' + pad(m) + '-' + pad(s.big + 1));

  function categoriesCard() {
    return '<div class="card"><h2>Categories</h2><p class="t-meta">The device picks from this list (up to 12). Renaming or deleting one never changes past Expenses.</p>' +
      categories.map((c) => '<div style="display:flex;gap:8px;align-items:center;min-height:52px;border-bottom:1px solid var(--border-color)"><span style="flex:1">' + esc(c) + '</span>' + (c === 'Other' ? '<span class="t-meta">always last</span>' : '<button class="btn">Rename</button><button class="btn btn-danger">Delete</button>') + '</div>').join('') + '</div>';
  }

  // ---------- B (Ledger), three sub-variants: 1 stat strip, 2 title + arrows, 3 month tabs ----------
  const SHADES = ['var(--font-color)', 'var(--accent-color)', 'var(--label-color)', 'var(--muted-color)', 'var(--control-border)', 'var(--border-color)', 'repeating-linear-gradient(45deg,var(--font-color) 0 2px,transparent 2px 5px)', 'repeating-linear-gradient(-45deg,var(--accent-color) 0 2px,transparent 2px 5px)'];
  // Locked (#155): stat strip, month picker (3) with the arrows flanking the hero (2), slimmed down.
  function neighbour(d) { let mm = m + d, yy = y; if (mm < 1) { mm = 12; yy--; } if (mm > 12) { mm = 1; yy++; } return { yy, mm, label: MONTHS[mm - 1].slice(0, 3) + (yy !== y ? ' ' + String(yy).slice(2) : '') }; }
  let pickerOpen = false;
  function picker() {
    let grid = '';
    for (let mm = 1; mm <= 12; mm++) {
      const tot = monthItems(y, mm).reduce((s, e) => s + e.amount, 0);
      const fut = y * 12 + mm > 2026 * 12 + 12;
      grid += '<button data-goto="' + y + '-' + mm + '"' + (mm === m ? ' aria-current="true"' : '') + (fut ? ' disabled' : '') + '>' + MONTHS[mm - 1].slice(0, 3) + '<small class="num">' + (tot ? short(tot) : '—') + '</small></button>';
    }
    return '<div class="mpop" role="dialog" aria-label="Pick a month"><div class="myear"><button data-year="-1" aria-label="Previous year">‹</button><b>' + y + '</b><button data-year="1" aria-label="Next year"' + (y >= 2026 ? ' disabled' : '') + '>›</button></div><div class="mgrid">' + grid + '</div></div>';
  }
  function heroTop() {
    const dis = isNow() ? ' disabled' : '';
    return '<button class="fl l" data-shift="-1" aria-label="Previous month">‹<small>' + neighbour(-1).label + '</small></button>' +
      '<button class="fl r" data-shift="1" aria-label="Next month"' + dis + '>›<small>' + neighbour(1).label + '</small></button>' +
      '<div class="hmonth"><button class="mname" id="mopen" aria-expanded="' + pickerOpen + '">' + monthName() + '<span class="caret" aria-hidden="true">▾</span></button>' + (pickerOpen ? picker() : '') + '</div>';
  }
  function stats(s) {
    const big = s.bigAmt ? bigLabel(s) : '—';
    return '<div class="strip"><div><div class="l">Per day</div><div class="v num">' + short(s.per) + '</div><div class="s">' + s.days + ' days</div></div><div><div class="l">Biggest Day</div><div class="v num">' + (s.bigAmt ? short(s.bigAmt) : '—') + '</div><div class="s">' + big + '</div></div><div><div class="l">Expenses</div><div class="v num">' + s.count + '</div><div class="s">this month</div></div></div>';
  }
  function renderB() {
    const s = summary();
    let html = '<div class="vB"><div class="hero flank">' + heroTop();
    html += '<div class="total num">' + rupiah(s.total) + '</div><div class="sub">' + pctText(s) + '</div></div>' + stats(s);
    if (s.cats.length) {
      html += '<div class="stack">' + s.cats.map((c, i) => '<span title="' + esc(c.name) + '" style="width:' + (c.amount * 100) / s.total + '%;background:' + SHADES[i % SHADES.length] + '"></span>').join('') + '</div>';
      html += '<div class="legend">' + s.cats.map((c, i) => '<div><span class="sw" style="background:' + SHADES[i % SHADES.length] + '"></span>' + esc(c.name) + '<span class="r num">' + short(c.amount) + ' · ' + c.share + '%</span></div>').join('') + '</div>';
    }
    html += eachDay(s);
    html += '<div class="ledger">';
    const g = byDay(s.items);
    Object.keys(g).forEach((d) => {
      html += '<div class="day"><span>' + dayLabel(d) + '<small>' + g[d].length + '</small></span><span class="num">' + rupiah(g[d].reduce((a, e) => a + e.amount, 0)) + '</span></div>';
      g[d].forEach((e) => { html += '<div class="e" data-toggle><span class="cat">' + esc(e.cat) + '</span><span class="note">' + esc(e.note || '—') + '</span><b class="num">' + rupiah(e.amount) + '</b></div><div class="acts"><button class="btn">Edit</button><button class="btn btn-danger" data-del="' + e.id + '">Delete</button></div>'; });
    });
    if (!s.items.length) html += '<p class="muted" style="text-align:center;padding:24px 0">No Expenses this month.</p>';
    html += '</div><details class="card"><summary>Manage Categories (' + categories.length + ')</summary>' + categoriesCard().replace('<div class="card">', '<div>') + '</details>';
    html += '<button class="btn btn-primary fab" id="fab">+ Add Expense</button>';
    html += '<dialog id="sheet"><form id="addform"><h3 style="margin:0 0 6px">Add an Expense</h3><input type="number" name="amount" placeholder="Amount (Rp)" required min="1" inputmode="numeric" /><select name="cat">' + catOptions() + '</select><input name="note" placeholder="Note (optional)" /><input type="date" name="day" value="' + TODAY + '" max="' + TODAY + '" /><div style="display:flex;gap:8px;justify-content:flex-end"><button type="button" class="btn" id="sheetclose">Cancel</button><button class="btn btn-primary">Add</button></div></form></dialog>';
    return html + '</div>';
  }

  // ---------- wiring ----------
  const app = document.getElementById('app');
  function render() {
    app.innerHTML = renderB();
    const t = document.getElementById('mtabs'); if (t) { const a = t.querySelector('[aria-current]'); if (a) t.scrollLeft = a.offsetLeft - t.clientWidth / 2 + a.clientWidth / 2; }
  }
  document.addEventListener('click', (e) => { if (pickerOpen && !e.target.closest('.hmonth')) { pickerOpen = false; render(); } });
  addEventListener('keydown', (e) => { if (e.key === 'Escape' && pickerOpen) { pickerOpen = false; render(); } });
  app.addEventListener('click', (e) => {
    const t = e.target.closest('button,[data-toggle]');
    if (!t) return;
    if (t.dataset.shift) shift(+t.dataset.shift);
    else if (t.dataset.goto) { const [yy, mm] = t.dataset.goto.split('-'); y = +yy; m = +mm; pickerOpen = false; render(); }
    else if (t.id === 'mopen') { pickerOpen = !pickerOpen; render(); }
    else if (t.dataset.year) { y += +t.dataset.year; render(); }
    else if (t.dataset.del) { expenses.splice(expenses.findIndex((x) => x.id === t.dataset.del), 1); render(); }
    else if (t.hasAttribute('data-toggle')) t.classList.toggle('open');
    else if (t.id === 'fab') document.getElementById('sheet').showModal();
    else if (t.id === 'sheetclose') document.getElementById('sheet').close();
  });
  app.addEventListener('submit', (e) => {
    e.preventDefault();
    const f = new FormData(e.target);
    const d = f.get('day') || TODAY;
    add(d, +f.get('amount'), f.get('cat'), f.get('note'));
    y = +d.slice(0, 4); m = +d.slice(5, 7);
    render();
  });
  render();
})();
