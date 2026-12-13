---
name: obs-native-dock
description: Use when implementing or repairing native OBS Qt docks, menus, properties presentation, theme-aware controls, geometry, focus or frontend actions. Not for QSS theme authoring, Browser Source HTML or libobs processing.
---

# Native dock and UI

Inspect the real host, Qt/frontend SDK, widget ownership, current theme,
existing action and the actual failing geometry/state. Read the Qt, themes
and native docks section of docs/ENGINEERING_GUIDE.md.

1. Choose QWidget content with add_dock_by_id or an existing QDockWidget
   with add_custom_qdock, according to the matching header and ownership
   contract. Register layout-persistent docks before OBS restores its
   saved layout; defer scene-dependent work until FINISHED_LOADING. Provide a
   discoverable reopen action and preserve visibility/layout; do not force
   an optional dock open. Pair callbacks, actions and workers with teardown.
2. Keep widget changes on the GUI thread. Guard queued work against
   destroyed objects; defer rebuild/destruction of menu owners until their
   menu finishes. Re-resolve host controls that OBS replaces. Preserve
   native action identity, keyboard operation and Studio Mode semantics.
   Invalidate queued selections/inspections on scene collection changes.
   For read-only native property introspection, resolve the exact public
   source or attached filter again, bound recursive group/schema traversal,
   omit text, passwords, paths and compound values, and release properties
   and settings. Do not imply write capability from schema discovery.
   Native probes should wait on bounded observed state, not fixed cleanup
   delays that race queued dispatch.
3. Derive geometry from actual available width, text metrics, DPI and
   appearance scale. Keep circular hit targets square, reserve hover
   action slots, and clamp radii to control size. Use the active surface's
   palette/semantic icon classes; preserve native, Colorway and fallback
   themes. Treat transparent palette roles differently from opaque black.
4. Reproduce narrow width, focus/edge popup, selection, theme switch and
   close/reopen behavior as applicable. Use actual Qt widget tests and an
   isolated native window-system display for popup positioning; offscreen
   tests do not prove desktop focus behavior. Do not move the live cursor.
5. Load the staged plugin in isolated OBS and exercise the affected dock
   or action. Capture geometry or pixels where visual behavior matters;
   confirm shutdown and no unintended user setting changes. In this starter,
   tests/verify-dock-host.sh exercises actual native menu/scene events and
   visibility across three isolated desktop launches (matching SDK/host).

If the required runtime boundary cannot be exercised, follow the shared
[blocked-verification rule](../README.md#blocked-runtime-verification).

Completion: the observable GUI action, layout and visibility contract work
in the tested host. Static style strings or a headless module load are
not GUI acceptance.
