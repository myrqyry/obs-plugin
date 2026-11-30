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
use obs-starter-maintenance for template/generator work.
