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
