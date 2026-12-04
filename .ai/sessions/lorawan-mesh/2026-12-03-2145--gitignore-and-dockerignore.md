# .gitignore + .dockerignore prepared before first push

- **Date:** 2026-12-03 21:45
- **Developer:** user + planning agent
- **Topic:** lorawan-mesh

## Request

User asked to update `.gitignore` and create `.dockerignore` before pushing to GitHub.

## What was done

**`.gitignore`** — comprehensive, project-specific. Covers:
- Secrets (`.env`, `*.pem`, `*.key`, `secrets/`, `credentials.json`, all AGENTS.md `secret-hygiene` patterns).
- Build outputs (`**/build/`, CMake caches, `*.o`, `*.obj`, `*.uf2`, `*.elf`, `*.bin`, `*.hex`, `*.map`).
- Pico SDK fetched sources (`**/pico-sdk/`, `**/_deps/`).
- Node/Python, editor/OS noise, logs.
- Leftover Flutter template (`AGENTS.flutter.md`, `rules-site/` — still in the working tree but ignored since the user hasn't confirmed removal).

**`.dockerignore`** — keeps the Docker build context small. The pico-build image only COPYs `infra/pico-build.sh`; everything else is bind-mounted at runtime. Excludes `.git`, build outputs, `.claude/`, `.ai/`, secrets, and the leftover Flutter template.

**Unstaged wrongly-added artifacts:**
- `git rm --cached -rf firmware/pico-sensor/build/ firmware/pico-tx/build/` — 60+ CMake cache files, `.uf2`, `.elf`, `.bin`, `.hex`, `.map` objects.
- `git rm --cached -rf AGENTS.flutter.md rules-site/` — leftover templates, now covered by `.gitignore`.

## Notable findings

- **No commit needed.** The index (`git status --short`) now shows 36 clean-stage files (source code, config, memory files). No build artifacts, no secrets, no Flutter templates.
- **`AGENTS.flutter.md` and `rules-site/` are still present in the working tree.** They are `.gitignore`d but not deleted. Per the initial-planning session memory, removal is pending user confirmation. If the user runs `git push` now, these files won't go to GitHub.

## Verification

```bash
git status --short
# 36 staged files (no .uf2, no .elf, no .env, no .pem, no .key, no secrets/)
git log --oneline
# (no commits yet — fresh repo)
```

## Open threads

- **Push pending.** Files staged but not committed. The user pushes per `no-agent-push` skill.
- **AGENTS.flutter.md + rules-site/ in working tree.** Ignored but present. User may want to `rm -rf` them in a follow-up.