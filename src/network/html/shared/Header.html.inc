<header class="brand">
  <div class="brand-inner">
    <h1>
      <a class="brand-link" href="/"
        ><img
          class="brand-logo"
          src="/assets/flyleaf-icon.svg"
          alt=""
          width="32"
          height="32"
        /><span class="brand-word">flyleaf</span></a
      >
    </h1>
    <nav class="nav-links desktop-nav">
      <a href="/">Home</a>
      <a href="/files">File Manager</a>
      <a href="/tasks">Tasks &amp; Habits</a>
      <a href="/expenses">Expenses</a>
      <a href="/settings">Settings</a>
      <a href="/fonts">Fonts</a>
      <a href="/artwork">Artwork</a>
      <a href="/plugins">Plugins</a>
    </nav>
  </div>
  <details class="mobile-nav">
    <summary aria-label="Navigation menu">
      <svg class="icon menu-open" viewBox="0 0 24 24">
        <path d="M4 7h16M4 12h16M4 17h16" /></svg
      ><svg class="icon menu-close" viewBox="0 0 24 24">
        <path d="m6 6 12 12M6 18 18 6" />
      </svg>
    </summary>
    <nav class="nav-links mobile-links">
      <a href="/">Home</a>
      <a href="/files">File Manager</a>
      <a href="/tasks">Tasks &amp; Habits</a>
      <a href="/expenses">Expenses</a>
      <a href="/settings">Settings</a>
      <a href="/fonts">Fonts</a>
      <a href="/artwork">Artwork</a>
      <a href="/plugins">Plugins</a>
    </nav>
  </details>
  <script>
    // The server sets cpPlugins=1 on every page while plugins are enabled.
    if (!document.cookie.split('; ').includes('cpPlugins=1')) {
      document.querySelectorAll('.brand a[href="/plugins"]').forEach((a) => a.remove());
    }
    // Mark the current page's nav item; the CSS inverts it.
    document.querySelectorAll('.brand .nav-links a').forEach((a) => {
      const p = location.pathname.replace(/\/+$/, '') || '/';
      if (a.getAttribute('href') === p) a.setAttribute('aria-current', 'page');
    });
  </script>
</header>
