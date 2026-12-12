# apps/web-frontend

Vite + React + Tailwind single-page dashboard. Source-only — built once at image-build time into `apps/web/public/`, then served as static assets by the C++ `apps/web` binary.

Status: **scaffold** — `package.json`, `vite.config.ts`, `tsconfig.json`, Tailwind config, and a minimal `App.tsx` shell with all 7 tabs (PRD §8) are in place. No real components yet; that work lands in P1/P2/P3.

## Development

```bash
npm install
npm run dev          # Vite dev server on :5173 with proxies to /api → :8080 and /ws → :8080
npm run typecheck    # tsc --noEmit
npm run build        # outputs to ../web/public/
```

The dev proxies assume `apps/web` (`:8080`) and `apps/gateway` (also `:8080`, via Caddy in prod) are running locally.

## Production build

The Docker image's `web-frontend-build` stage runs `npm ci && npm run build`, then the resulting `apps/web/public/` is mounted read-only into the `apps/web` container at runtime.

## Dependencies

- React 18
- three.js (3D PCA blob in Drift tab)
- Tailwind CSS
- TypeScript 5

The TypeScript mirror of the wire contract lives at `contract/web/` and is reachable in source via the `@contract/*` path alias (set in both `vite.config.ts` and `tsconfig.json`).
