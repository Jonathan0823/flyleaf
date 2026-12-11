// PROTOTYPE for #144: web Tasks & Habits (Today) variants in the B "ledger" language. Throwaway.
(function () {
  const P = window.PROTO;
  const q = new URLSearchParams(location.search);
  const variant = (q.get('variant') || 'A').toUpperCase();
  document.documentElement.className = q.get('theme') === 'dark' ? 'dark' : 'light';
  addEventListener('keydown', (e) => {
    if (e.target.closest && e.target.closest('input,textarea,select,[contenteditable]')) return;
    if (e.key === 'ArrowLeft' || e.key === 'ArrowRight') parent.postMessage({ protoKey: e.key }, '*');
  });
  const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  const API_NOTE = '<p class="note-api">Prototype note: ticking Habits and their history on the web needs #152.</p>';

  function taskRow(t) {
    const due = P.dueText(t);
    const late = P.dayDiff(t.due) < 0 && !t.done;
    const meta = [due ? '<span class="' + (late ? 'late' : '') + '">' + due + '</span>' : '', t.rep ? 'repeats ' + esc(t.rep) : '', t.pinned ? 'pinned' : ''].filter(Boolean).join(' · ');
    return '<div class="trow' + (t.done ? ' done' : '') + '"><button class="tick' + (t.done ? ' on' : '') + '" data-tick="' + t.id + '" aria-label="Tick">' + (t.done ? '✓' : '') + '</button>' +
      '<div class="t" data-open><b>' + esc(t.title) + '</b>' + (meta ? '<span class="meta">' + meta + '</span>' : '') + '</div></div>' +
      '<div class="acts"><button class="btn" data-pin="' + t.id + '">' + (t.pinned ? 'Unpin' : 'Pin for today') + '</button><button class="btn">Repeat…</button><button class="btn">Edit</button><button class="btn btn-danger" data-del="' + t.id + '">Delete</button></div>';
  }
  const groups = () => {
    const g = { overdue: [], today: [], pinned: [], done: [], later: [] };
    P.tasks.forEach((t) => g[P.bucket(t)].push(t));
    g.later.sort((a, b) => (a.due || '9') < (b.due || '9') ? -1 : 1);
    return g;
  };
  function counts() {
    const g = groups();
    const todayN = g.overdue.length + g.today.length + g.pinned.length + g.done.length;
    return { g, todayN, doneN: g.done.length, lateN: g.overdue.length, hDone: P.habits.filter((h) => h.ticked).length };
  }
  function hero(c) {
    return '<div class="hero"><div class="sub">Thursday</div><div class="total">11 December</div>' +
      '<div class="strip"><div><div class="l">Tasks</div><div class="v num">' + c.doneN + '<small>/' + c.todayN + '</small></div><div class="s">done today</div></div>' +
      '<div><div class="l">Overdue</div><div class="v num' + (c.lateN ? ' late' : '') + '">' + c.lateN + '</div><div class="s">' + (c.lateN ? 'oldest ' + P.dueText(P.tasks.filter((t) => P.bucket(t) === 'overdue').sort((a, b) => a.due < b.due ? -1 : 1)[0]) : 'none') + '</div></div>' +
      '<div><div class="l">Habits</div><div class="v num">' + c.hDone + '<small>/' + P.habits.length + '</small></div><div class="s">' + P.reading.minutesToday + ' min read</div></div></div></div>';
  }
  function sheet() {
    return '<button class="btn btn-primary fab" id="fab">+ Add</button>' +
      '<dialog class="sheet" id="sheet"><form id="addform"><div class="segs"><button type="button" aria-pressed="true">Task</button><button type="button" aria-pressed="false">Habit</button></div>' +
      '<input name="title" placeholder="What needs doing?" required /><input type="date" name="due" value="' + P.TODAY + '" /><select><option>Doesn\'t repeat</option><option>Every N days</option><option>On weekdays…</option><option>Monthly on a date</option></select>' +
      '<label style="display:flex;gap:8px;align-items:center;min-height:44px"><input type="checkbox" style="min-height:auto" /> Pin for today</label>' +
      '<div style="display:flex;gap:8px;justify-content:flex-end"><button type="button" class="btn" id="sheetclose">Cancel</button><button class="btn btn-primary">Add</button></div></form></dialog>';
  }
  function habitTiles() {
    return '<div class="habits">' + P.habits.map((h) => {
      const pct = h.link === 'read' || h.link === 'focus' ? Math.min(100, (h.progress * 100) / h.amount) : 0;
      return '<button class="htile' + (h.ticked ? ' on' : '') + '" data-habit="' + h.id + '"><span class="n">' + (h.ticked ? '✓ ' : '') + esc(h.title) + '</span><span class="s">' +
        (h.streak ? h.streak + ' days' : 'best ' + h.best) + (P.linkText(h) ? ' · ' + P.linkText(h) : '') + '</span>' + (pct && !h.ticked ? '<div class="p"><i style="width:' + pct + '%"></i></div>' : '') + '</button>';
    }).join('') + '</div>';
  }

  // T-A: Today ledger. Hero + Habit tiles + Task sections (Overdue / Today / Pinned / Done today), "All open" folded.
  function renderA() {
    const c = counts(), g = c.g;
    let h = hero(c);
    h += '<div class="sec"><span>Habits</span><small>' + c.hDone + ' of ' + P.habits.length + '</small></div>' + habitTiles() + API_NOTE;
    if (g.overdue.length) h += '<div class="sec late"><span>Overdue</span><small>' + g.overdue.length + '</small></div>' + g.overdue.map(taskRow).join('');
    h += '<div class="sec"><span>Today</span><small>' + (g.today.length + g.pinned.length) + '</small></div>' + g.today.concat(g.pinned).map(taskRow).join('');
    if (g.done.length) h += '<div class="sec"><span>Done today</span><small>' + g.done.length + '</small></div>' + g.done.map(taskRow).join('');
    h += '<details class="card" style="margin-top:24px"><summary style="min-height:44px;display:flex;align-items:center;font-weight:600;cursor:pointer">All open Tasks (' + g.later.length + ' more)</summary>' + g.later.map(taskRow).join('') + '</details>';
    return h + sheet();
  }

  // T-B: Week view. Habits as a 7-day dot strip with streaks, Tasks bucketed by when (Overdue / Today / This week / Later / Someday).
  function renderB() {
    const c = counts(), g = c.g;
    const days = ['F','S','S','M','T','W','T'];
    let h = hero(c);
    h += '<div class="sec"><span>Habits</span><small>last 7 Days</small></div>';
    h += '<table class="week"><thead><tr><th></th>' + days.map((d, i) => '<th>' + d + '<br>' + (5 + i) + '</th>').join('') + '<th class="streak">Streak</th></tr></thead><tbody>' +
      P.habits.map((x) => '<tr><td class="name">' + esc(x.title) + (P.linkText(x) ? '<br><small class="muted" style="font-weight:400">' + P.linkText(x) + '</small>' : '') + '</td>' +
        x.week.map((v, i) => '<td><span class="dot' + (v ? ' on' : '') + (i === 6 ? ' today' : '') + '"' + (i === 6 ? ' data-habit="' + x.id + '" style="cursor:pointer"' : '') + '></span></td>').join('') +
        '<td class="num streak">' + x.streak + '<small> best ' + x.best + '</small></td></tr>').join('') + '</tbody></table>' + API_NOTE;
    const open = P.tasks.filter((t) => !t.done);
    const B = { 'Overdue': [], 'Today': [], 'This week': [], 'Later': [], 'Someday': [] };
    open.forEach((t) => { const d = P.dayDiff(t.due); (d === null ? (t.pinned ? B['Today'] : B['Someday']) : d < 0 ? B['Overdue'] : d === 0 ? B['Today'] : d <= 7 ? B['This week'] : B['Later']).push(t); });
    
    Object.keys(B).forEach((k) => { if (B[k].length) h += '<div class="sec' + (k === 'Overdue' ? ' late' : '') + '"><span>' + k + '</span><small>' + B[k].length + '</small></div>' + B[k].map(taskRow).join(''); });
    if (g.done.length) h += '<div class="sec"><span>Done today</span><small>' + g.done.length + '</small></div>' + g.done.map(taskRow).join('');
    return h + sheet();
  }

  // T-C: Agenda timeline. Habit progress rings across the top; Tasks hang off a vertical line by Day.
  function renderC() {
    const c = counts(), g = c.g;
    let h = hero(c) + '<div class="sec"><span>Habits</span><small>' + c.hDone + ' of ' + P.habits.length + '</small></div>';
    h += '<div class="rings">' + P.habits.map((x) => {
      const p = x.ticked ? 100 : (x.link === 'read' || x.link === 'focus') ? Math.min(100, (x.progress * 100) / x.amount) : 0;
      return '<button data-habit="' + x.id + '"><span class="ring" style="--p:' + p + '"><span>' + (x.ticked ? '✓' : x.streak || '·') + '</span></span>' + esc(x.title) + '</button>';
    }).join('') + '</div>' + API_NOTE;
    const byDay = {};
    P.tasks.filter((t) => !t.done).forEach((t) => {
      const d = P.dayDiff(t.due);
      const k = d === null ? (t.pinned ? '0' : 'z') : d < 0 ? '-' : String(d);
      (byDay[k] = byDay[k] || []).push(t);
    });
    const label = (k) => k === '-' ? 'Overdue' : k === '0' ? 'Today' : k === '1' ? 'Tomorrow' : k === 'z' ? 'Someday' : P.dueText(byDay[k][0]);
    const keys = Object.keys(byDay).sort((a, b) => (a === '-' ? -1 : b === '-' ? 1 : a === 'z' ? 1 : b === 'z' ? -1 : +a - +b));
    h += '<div class="tl">' + keys.map((k) => '<div class="day' + (k === '0' ? ' now' : '') + (k === '-' ? ' late' : '') + '">' + label(k) + '</div>' + byDay[k].map(taskRow).join('') +
      (k === '0' && g.done.length ? g.done.map(taskRow).join('') : '')).join('') + '</div>';
    return h + sheet();
  }

  const app = document.getElementById('app');
  function render() { app.innerHTML = variant === 'B' ? renderB() : variant === 'C' ? renderC() : renderA(); }
  app.addEventListener('click', (e) => {
    const t = e.target.closest('button,[data-open],[data-habit]');
    if (!t) return;
    const find = (id) => P.tasks.find((x) => x.id === id);
    if (t.dataset.tick) { P.tick(find(t.dataset.tick)); render(); }
    else if (t.dataset.habit) { const x = P.habits.find((y) => y.id === t.dataset.habit); x.ticked = !x.ticked; x.week[6] = x.ticked ? 1 : 0; x.streak += x.ticked ? 1 : -1; if (x.streak < 0) x.streak = 0; render(); }
    else if (t.dataset.pin) { const x = find(t.dataset.pin); x.pinned = !x.pinned; render(); }
    else if (t.dataset.del) { P.tasks.splice(P.tasks.findIndex((x) => x.id === t.dataset.del), 1); render(); }
    else if (t.hasAttribute('data-open')) t.parentElement.classList.toggle('open');
    else if (t.id === 'fab') document.getElementById('sheet').showModal();
    else if (t.id === 'sheetclose') document.getElementById('sheet').close();
  });
  app.addEventListener('submit', (e) => {
    e.preventDefault();
    const f = new FormData(e.target);
    P.tasks.push({ id: 't' + Date.now(), title: f.get('title'), due: f.get('due') || null, pinned: false, rep: '', done: false });
    render();
  });
  render();
})();
