---
name: obs-visual-showcase
description: Capture real OBS plugin effect previews, animated galleries, native dock and properties screenshots, before/after comparisons or README visuals. Use actual loaded code and isolated fixtures; not mockups or ordinary UI implementation.
---

# OBS visual showcase

Choose the capture lane before touching a live profile. Prefer the plugin's
existing verified harness; otherwise use scripts/visual-showcase for Linux
source/filter captures. Never substitute a fabricated UI or a shader-only
approximation for an actual plugin screenshot.

## Rendered effects and generators

1. Build and stage the exact module, assets and matching libobs SDK. Inventory
   registered source/filter IDs and actual settings/defaults from source and
   runtime. Use public or generated synthetic footage, not production media.
2. Define a small JSON list of cases with slug, label, kind (baseline, filter,
   source), id and settings object. Include a dry baseline; enumerate every
   effect/preset the user asked to showcase. A source case needs its own
   explicit settings and size. Record why cases are omitted.
3. Build the standalone tool with
   `cmake -S scripts/visual-showcase -B /path/to/build -Dlibobs_DIR=/path/to/sdk/lib/cmake/libobs`
   and `cmake --build /path/to/build`. Run
   `python3 scripts/visual-showcase/capture.py /path/to/build/obs-visual-capture MODULE DATA CLIP CASES.json NEW_OUTPUT`.
   Use --animated for temporal effects and --display for the local GPU if
   needed. Dependencies: FFmpeg, Pillow, Xvfb/xauth for software mode.
   The tool uses a new HOME per case and doesn't open the user's scenes.
   It is process isolation, not a sandbox for untrusted native code.
4. Inspect the actual pixels/contact sheet: reject black/blank frames,
   failed loads, unexpected bypass, and wrong settings; identical output
   may be intentional for a neutral preset; static outputs can compress to
   one WebP frame. Compare animation frames for
   temporal effects. The tool records hashes, settings, per-case logs and
   exact frame counts; do not mistake successful capture for visual correctness.
   Review logs/manifests for private paths or settings before publishing.
   Existing plugins can invoke the standalone tool from the starter checkout
   without changing their build or inheriting the starter.
   Use matching renderer/core data overrides if SDK paths differ.

## Native UI

1. Prefer the plugin's real native window test (Aftermarket
   tests/native/qt-commander-layout.py, starter tests/verify-dock-host.sh).
   Stage the plugin into a fresh private HOME/config and use Xvfb or another
   disposable display. Use only synthetic demo scenes and explicitly selected
   theme assets. Avoid loading unrelated user plugins, audio/capture devices,
   private source names or paths. Do not attach to the live OBS or move its cursor.
2. Use native Qt object identity, actions, observed visible state and geometry
   (Qt Commander if available); select a specific target for qt_screenshot.
   For complete window captures use only the isolated window/display.
   QWidget::grab can document widgets but does not prove actual desktop
   popup/focus behavior. Capture real dock, settings, menus, narrow/wide and
   theme states as appropriate; verify close/reopen and owned process teardown.
3. Save per-state PNGs and a short manifest with module build/revision, OBS
   version, theme, display dimensions, fixture and action. Review the images
   for clipping, placeholders, private information and correct state. Preserve
   existing screenshot history; update README links only after inspection.

Completion: requested cases have actual, reviewed images with reproducible
settings and evidence. Report untested cases; never automatically publish.
