---
name: obs-visual-showcase
description: Capture real OBS plugin effect previews, animated galleries, native dock and properties screenshots, before/after comparisons or README visuals. Use actual loaded code and isolated fixtures; not mockups or ordinary UI implementation.
---

# OBS visual showcase

Choose the capture lane before launching OBS or any capture tool; never
touch the user's live profile. Prefer the plugin's existing verified harness;
otherwise use scripts/visual-showcase for Linux source/filter captures.
If required tooling, a matching SDK or an isolated display is unavailable,
stop the affected capture lane and report the missing prerequisite. On other
platforms require a separately verified native harness. Do not install
dependencies or substitute live OBS, mockups or shader-only approximations
to work around missing prerequisites.

## Rendered effects and generators

1. Build and stage the exact module, assets and matching libobs SDK. Inventory
   registered source/filter IDs and actual settings/defaults from source and
   runtime. Use public or generated synthetic footage, not production media.
2. Define a small JSON list of cases with slug, label, kind (baseline, filter,
   source), id and settings object. Include a dry baseline; enumerate every
   effect/preset the user asked to showcase. A source case needs its own
   explicit settings and size. Record why cases are omitted.
3. Locate scripts/visual-showcase in this repo or the starter checkout.
   Existing plugins can invoke it from the starter without inheriting the
   starter or changing their build; resolve that checkout before proceeding.
   Check FFmpeg, Pillow, Xvfb/xauth (software mode), matching libobs SDK
   and module/assets before launch. Use a fresh out-of-tree build directory
   to avoid stale CMake/SDK state and a new, nonexistent NEW_OUTPUT under
   scratch storage outside the working tree (prefer available bulk storage).
   From the checkout containing the tool, build with
   `cmake -S scripts/visual-showcase -B /path/to/build -Dlibobs_DIR=/path/to/sdk/lib/cmake/libobs`
   and `cmake --build /path/to/build`. Verify the runner loads the intended
   libobs and use matching OBS_SHOWCASE_GRAPHICS_MODULE and
   OBS_SHOWCASE_CORE_DATA overrides if needed. Run
   `python3 scripts/visual-showcase/capture.py /path/to/build/obs-visual-capture MODULE DATA CLIP CASES.json NEW_OUTPUT`
   with absolute artifact paths. Use --animated for temporal effects.
   If software Xvfb rendering fails or lacks required GPU support, retry
   into fresh staging using --display only on a suitable, explicitly
   selected GPU display; this lane renders offscreen, never captures the
   desktop or drives its cursor. Otherwise report the blocker.
   The tool uses a new HOME per case and doesn't open the user's scenes.
   It is process isolation, not a sandbox for untrusted native code.
4. Inspect the actual pixels/contact sheet: reject black/blank frames,
   failed loads, unexpected bypass, and wrong settings; identical output
   may be intentional for a neutral preset; static outputs can compress to
   one WebP frame. Compare animation frames for
   temporal effects. The tool records hashes, settings, per-case logs and
   exact frame counts; do not mistake successful capture for visual correctness.
   Pre-check non-black/nonuniform pixels, decoded frame counts and
   differences against the dry baseline where appropriate. If this runtime
   cannot view images, record those checks as automated evidence only:
   visual review is pending. Do not promote assets or change README links
   until a human or image-capable reviewer actually inspects the output.
   Review logs/manifests and image content for private paths/settings;
   redact private local paths in public copies, retain raw evidence privately.

## Native UI

1. Prefer the plugin's real native window test (for example its native Qt
   layout harness, or starter tests/verify-dock-host.sh when present).
   Stage the plugin into a fresh private HOME/config and use Xvfb or another
   disposable display. Use only synthetic demo scenes and explicitly selected
   theme assets. Avoid loading unrelated user plugins, audio/capture devices,
   private source names or paths. Do not attach to the live OBS or move its cursor.
2. Use native Qt object identity, actions, observed visible state and geometry
   (a native Qt inspection tool if available); select a specific target
   for the screenshot operation.
   For complete window captures use only the isolated window/display.
   QWidget::grab can document widgets but does not prove actual desktop
   popup/focus behavior. Capture real dock, settings, menus, narrow/wide and
   theme states as appropriate; verify close/reopen.
3. Save per-state PNGs and a short manifest (module build/revision, OBS
   version, theme, display dimensions, fixture and action) in a new
   out-of-tree staging directory, never directly over tracked screenshots.
   Review images for clipping, placeholders, private information and correct
   state. Apply the rendered lane's non-vision rule: automated geometry and
   pixel checks are not visual review. Promote only inspected, privacy-safe
   assets; preserve existing screenshot history and update README links
   only after inspection.

For both lanes, on success, failure or timeout, verify teardown of only the
processes/displays you own (including OBS, Xvfb and capture children).
Clean up owned temporary HOME/config directories; preserve useful private
failure evidence separately. Never kill unrelated processes or remove
existing assets to recover from a failed capture.

Completion: requested cases have actual, reviewed images with reproducible
settings and evidence. Report untested cases; never automatically publish.
