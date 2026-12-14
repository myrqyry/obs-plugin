# OBS starter
Use this repository for reusable starter code, generated-project tooling, and
caller adapters. Shared SDK, packaging and verification mechanisms belong in
obs-plugin-ci, not a second implementation here. Read ACTIVE_WORK.md.
Keep the original OBS 31.1.1 upstream path available until the replacement
platform matrix is qualified. Do not publish or migrate other plugins merely
because this starter passes local tests. No live OBS installation is needed
for the generic template; use isolated module loading and staged packages.

Read the relevant sections of docs/ENGINEERING_GUIDE.md; consult
docs/PATTERN_SOURCES.md for origin and evidence before adapting code.

Select the narrowest project-local procedure from skills/README.md;
use obs-starter-maintenance for template/generator work and
obs-runtime-pinning with docs/RUNTIME_ADOPTION.md for fleet header pins.

<!-- meristem:start -->
## Meristem project continuity

This repository uses Meristem project state.

Before non-trivial work:

1. Treat current repository/runtime evidence as the authority for what exists now.
2. Read `.meristem/PROJECT.md` for durable project purpose, invariants, and architecture boundaries when relevant.
3. If `ACTIVE_WORK.md` exists, read it for the current objective, locked decisions, constraints, verification state, and unresolved uncertainty.
4. Consult `.meristem/DECISIONS.md`, `LEARNINGS.md`, `ERRORS.md`, or `FEATURE_REQUESTS.md` only when they can materially change the current task.
5. Do not promote session detail into durable files merely because it is recent. Persist consequential state before dependent continuation when losing it would make later work expensive or misleading.
6. Preserve existing project conventions and working state. Do not broadly rewrite configuration or clean up unrelated code for convenience.
7. Verify user-visible outcomes before claiming completion.
8. Treat canonical `.meristem/*.md` files and `ACTIVE_WORK.md` as commit-safe repository knowledge. Keep secrets, personal continuity, raw conversations, and machine-specific state out of them; use `.meristem/local/` only for repo-local private/machine state.

Use the narrowest capable tool or specialist. Current source and runtime truth outrank stale continuation notes.
<!-- meristem:end -->
