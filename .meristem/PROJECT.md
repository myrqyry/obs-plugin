<!-- meristem-template:v1 -->
# Project

## Purpose

Maintained native OBS Studio plugin starter derived from the upstream
`obs-plugintemplate`. It generates small plugins from selected features,
provides reusable runtime utilities and caller adapters, and preserves the
upstream-compatible build path. It is a developer template, not an end-user
plugin.

## Invariants

- Keep the original OBS 31.1.1 dependency/build/release path until its
  replacement platform matrix is qualified.
- Keep optional capabilities opt-in; a minimal generated plugin must not
  inherit Rust, ONNX, CUDA/OpenGL, Qt, or other unselected dependencies.
- Shared SDK provisioning, packaging, and verification engines belong in
  `obs-plugin-ci`; this repository owns starter code and caller adapters.
- Do not publish or migrate other plugins solely because this starter passes
  local tests. Do not install the generic template into a live OBS profile to
  prove it works.

## Architecture and boundaries

`scripts/` owns project generation and buildspec validation; `src/` owns the
native starter module, selected features, and portable runtime utilities;
`tests/` owns generator, metadata, and native regression coverage. CMake,
presets, `buildspec.json`, `.github/`, and `build-aux/` define the local and
caller build surfaces. The shared qualification/package engine is external in
`obs-plugin-ci` and must be consumed through its established caller contract.

`docs/ENGINEERING_GUIDE.md` is the reusable technical guide;
`docs/PATTERN_SOURCES.md` records provenance and validation boundaries.
`skills/README.md` routes task procedures. `ACTIVE_WORK.md` records the
current continuation checkpoint. This project state is an index to those
authorities, not a replacement for their detailed evidence.

## Known-good workflows

Follow `AGENTS.md` and `skills/README.md`, then the relevant sections of the
engineering guide and selected local procedure. The README documents the
generator invocation, manifest checks, and Linux native build/test workflow;
the guide's Build and Distribution and Verification Ladder sections define
required evidence. Use the shared engine for SDK/package qualification rather
than duplicating it here.

## Verification

Distinguish generator/metadata tests, compilation, native CTests, staged
module load/unload, package inspection, and actual host/GPU/provider behavior.
Claims involving audio, graphics, UI, inference, or packaging require evidence
from the corresponding real runtime path; a source assertion or compile alone
is insufficient. Report local versus hosted, hardware versus software, and
fixture versus actual-provider evidence explicitly. See the guide's
Verification Ladder and the current checkpoint in `ACTIVE_WORK.md`.

## Open structural uncertainty

Hosted and full desktop/graphics qualification is distinct from the native
headless checks described in the README; preserve those boundaries when
reporting support. Current platform/model-specific gaps belong in
`ACTIVE_WORK.md` and the relevant verification records, not as a generalized
claim here. No additional durable architecture conflict was found in the
bounded initialization pass.
