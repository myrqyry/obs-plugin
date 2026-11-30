# Current checkpoint — 2026-11-30

Goal: turn the original OBS plugin template into Loam's maintained starter,
backed by the existing shared CI engine. Do not duplicate SDK/packaging
mechanics or migrate working production plugins before qualification.

Implemented: safe logging (stack prefix, checked heap fallback, format
diagnostics), localized module metadata, Linux real-libobs CTests, generator
with no-overwrite behavior and metadata validation, build number and resource
glob corrections, targeted upstream packaging/CI fixes, and a manually
dispatched pinned shared Linux caller with verified staged module load.
Original OBS 31.1.1 dependency pin/legacy build and release paths remain.

Evidence: original logging allocation-failure test segfaulted (139); fixed
test passes. Original empty locale/metadata test failed; fixed load succeeds.
Three generator tests pass; generated sample-native project built and all
three native tests passed using installed Linux OBS 32.0.1. Local pinned
32.2.0 shared caller and isolated 33.0.3/FFmpeg 8.1.3 builds passed actual
module load and packaged layout checks. The OBS 33 run used caller build/stage
functions with explicit local FFmpeg library path, not the hosted cache path.
Hosted Windows/macOS and Linux CI/cache qualification not yet executed.

Next: qualify shared Linux workflow on GitHub when authorized/budget permits;
implement native Windows/macOS caller adapters and qualify before replacing
legacy workflows; add schema, additional archetypes, target-scoped warnings,
safe installer and Flatpak policies via shared CI. Do not install or publish
the generic template module in a live OBS profile.

## Ecosystem knowledge extraction

Distilled six relevant skill authorities and fourteen repository references
into docs/ENGINEERING_GUIDE.md with versioned provenance in
docs/PATTERN_SOURCES.md. Distinguish safe reusable mechanisms from
project-specific settings and unverified behavior. New projects inherit
the portable guide and an AGENTS.md entry point, not the template's
maintenance state or local provenance ledger. Existing SDK obs.hpp
ownership types are preferred over duplicate RAII code.

Timeline's source-privacy lesson reproduced using real CPack on a disposable
generated project: eight ignored-state canaries leaked before the fix;
all nine known private fixtures excluded afterwards, public source and
Meristem project marker retained. An initial combined regex was parsed
as separate CMake arguments and excluded everything; positive public
controls caught it, split regexes corrected. Shared Linux caller now runs
this regression before native CTests and package handoff. Local pinned
OBS 32.2.0 caller passed 3 generator tests, 1 source privacy test, 3 native
CTests, staged libobs load/unload, SHA-256 and ELF inspection. No full
secret-scanning claim. Remaining archetypes should implement the narrow
profiles in the guide, preserving distinct queue and provider semantics.
Other plugin checkouts and authored skills unchanged. Hosted qualification,
native Windows/macOS and additional archetypes remain outstanding.

## Repository-local skills

Added seven compact skills under skills/ using the established repository
convention (see Unscene). Six portable development procedures are
explicitly inherited by generated projects; the template-only maintenance
procedure, source ledger, and evaluation cases stay here. AGENTS.md and
the skill index route by task rather than loading every skill.
Existing Meristem skills and other repositories are unchanged.
Seven files passed the existing Meristem structure validator; all index
links resolved; the generated project's own generator and synthetic CPack
privacy test passed after initializing disposable Git, and its real native
module passed all three CTests. Independent agent routing and behavioral
evaluations remain pending; skills/EVALS.md defines candidate cases.
No global installation, hosted dispatch, publication, or live OBS changes.

## Daydream-derived portable safety notes

Extended worker guide and inherited skill with explicit writing/published/
reader lease lifetime, teardown cancellation predicate, startup vs
post-progress clock stall, and measurement boundaries. Documented the
shared sanitizer runner from obs-plugin-ci df41373; not a new packaging
engine. No upstream source copied; no production caller migration.
