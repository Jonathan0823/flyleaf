## Git Workflow

- Work on `<type>/<short-description>` branches from `main`; types are `feat`,
  `fix`, `refactor`, `docs`, `test`, `chore` and `perf`.
- Commit, push or publish only when the owner asks. Use `<type>: <summary>`.
- Exclude unrelated work and ignored outputs.
- `upstream-snapshots` branch: one snapshot commit per CrossPoint release, containing its
  exact tree and SHA. Merge it into `main`; never merge the `upstream` remote.
