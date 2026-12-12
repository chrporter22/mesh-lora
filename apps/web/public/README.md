# apps/web/public

This directory is populated by the Vite build at image-build time:

```bash
docker compose run --rm web-frontend-build
```

That runs `npm run build` inside `apps/web-frontend/`, which writes the static bundle here. The `apps/web` C++ binary serves this directory at runtime via `sendfile(2)` (PRD §4).

The directory is empty in dev — git-tracked `.gitkeep` keeps it present, and the real assets get added by the build step (not committed).
