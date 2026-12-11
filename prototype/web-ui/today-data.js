// PROTOTYPE mock data for Today (web + device). Throwaway, in memory.
window.PROTO = (function () {
  const TODAY = '2026-12-11';
  const tasks = [
    { id: 't1', title: 'Renew motorbike tax (STNK)', due: '2026-12-08', pinned: false, rep: '', done: false },
    { id: 't2', title: 'Reply to landlord about the water heater', due: '2026-12-10', pinned: false, rep: '', done: false },
    { id: 't3', title: 'Water the plants', due: '2026-12-11', pinned: false, rep: 'every 3 days', done: false },
    { id: 't4', title: 'Call Mom', due: '2026-12-11', pinned: false, rep: 'Sun, Thu', done: false },
    { id: 't5', title: 'Finish chapter 12 of Piranesi', due: null, pinned: true, rep: '', done: false },
    { id: 't6', title: 'Pay internet bill', due: '2026-12-11', pinned: false, rep: 'monthly on 11', done: true },
    { id: 't7', title: 'Buy coffee beans', due: '2026-12-12', pinned: false, rep: '', done: false },
    { id: 't8', title: 'Book dentist appointment', due: '2026-12-15', pinned: false, rep: '', done: false },
    { id: 't9', title: 'Back up the SD card', due: '2026-12-20', pinned: false, rep: '', done: false },
    { id: 't10', title: 'Sort old receipts', due: null, pinned: false, rep: '', done: false },
  ];
  // week: last 7 Days, oldest first, the last one is today. link: read minutes / focus sessions / first expense.
  const habits = [
    { id: 'h1', title: 'Read', link: 'read', amount: 20, progress: 12, unit: 'min', streak: 9, best: 21, week: [1,1,1,1,1,1,0] },
    { id: 'h2', title: 'Stretch', link: '', streak: 3, best: 14, week: [0,1,0,1,1,1,1] },
    { id: 'h3', title: 'Deep work', link: 'focus', amount: 2, progress: 2, unit: 'sessions', streak: 4, best: 6, week: [1,0,1,1,1,1,1] },
    { id: 'h4', title: 'Log spending', link: 'expense', amount: 1, progress: 0, unit: '', streak: 0, best: 30, week: [1,1,1,0,1,1,0] },
    { id: 'h5', title: 'No phone after 22:00', link: '', streak: 0, best: 5, week: [0,0,1,0,0,1,0] },
  ];
  habits.forEach((h) => { h.ticked = !!h.week[6]; });
  const reading = { minutesToday: 12, pagesToday: 18, book: 'Piranesi', percent: 64 };
  function dayDiff(s) { return s ? Math.round((new Date(s) - new Date(TODAY)) / 864e5) : null; }
  function bucket(t) {
    if (t.done) return 'done';
    const d = dayDiff(t.due);
    if (d !== null && d < 0) return 'overdue';
    if (d === 0) return 'today';
    if (t.pinned) return 'pinned';
    return 'later';
  }
  function dueText(t) {
    const d = dayDiff(t.due);
    if (d === null) return '';
    if (d === 0) return 'today';
    if (d === -1) return 'yesterday';
    if (d === 1) return 'tomorrow';
    if (d < 0) return -d + ' days late';
    const dt = new Date(t.due);
    return ['Sun','Mon','Tue','Wed','Thu','Fri','Sat'][dt.getDay()] + ' ' + dt.getDate() + ' Dec';
  }
  function tick(t) {
    if (t.rep && !t.done) { // recurring: moves to the next occurrence, shows under Done today
      t.done = true; t._wasRep = true;
    } else t.done = !t.done;
  }
  function linkText(h) {
    if (h.link === 'read') return h.progress + ' / ' + h.amount + ' min read';
    if (h.link === 'focus') return h.progress + ' / ' + h.amount + ' Focus Sessions';
    if (h.link === 'expense') return 'after the first Expense';
    return '';
  }
  return { TODAY, tasks, habits, reading, bucket, dueText, tick, linkText, dayDiff };
})();
