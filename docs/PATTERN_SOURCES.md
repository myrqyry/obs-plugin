# Pattern provenance — 2026-11-30

This is a local, source-linked extraction record for the engineering guide.
It is not a new verification run of all projects. The guide is portable;
this ledger is intentionally not copied into generated plugins. Repository
names below refer to Loam checkouts; full revision identifiers can be
resolved with git show. Read the actual relevant files at those revisions
before transplanting code. Do not publish private code, fixtures, tokens,
machine paths or project-local logs with the starter.

## Skill authority

Authored skills checkout: 56f65babddd3d13688bc321f6ea5656d9ecbea81.

| Skill | Distilled mechanisms |
| --- | --- |
| obs-plugin-development | SDK version gate; ownership; graphics-context contract; native filter pipeline; defaults/migration; real-time lane boundaries |
| obs-plugin-ci | Exact caller contracts; immutable pins; cache integrity; package and runtime qualification; installed-file ownership |
| obs-native-ui-development | Native action preservation; UI thread/lifetime; geometry/theme/focus checks |
| obs-theme-development | Modern theme layer and asset rules; semantic colors, DPI and appearance scaling |
| obs-shaderfilter-development | Keep native effects separate from shaderfilter ABI, defaults, alpha and feedback |
| verify-delivery / cultivating-skills | Distinguish structural tests, actual runtime behavior and candidate vs validated patterns |

The native plugin skill records an upstream OBS source verification and
OBS 32.2.0 Linux/OpenGL experiments. Native UI skill is a source-grounded
candidate, not an independently evaluated agent workflow. The guide does
not supersede the source skills.

## Project evidence

| Checkout/revision | Inspected evidence | Transferable mechanism / boundary |
| --- | --- | --- |
| obs-ui-augment (Aftermarket) 9180e52 | ACTIVE_WORK.md; src/plugin-theme-icons.h; tests/native/popup-dismiss-probe.cpp and plugin-icon-palette-probe.cpp (inventory) | Native action identity, deferred menu lifetime, palette/DPR-aware icon caching, layout based on measured geometry; actual recorded Qt/OBS checks |
| unscene ed7fca3 | src/theme-action-icon.hpp; src/plugin-theme-icons.hpp and tests/theme-test.cpp (inventory) | Probe native semantic icon classes; reject generic/opaque checkbox art; tint based on surface; current dirty edits not used as evidence |
| colorway f015e9a | .meristem/LEARNINGS.md; test/plugin-icons.test.js, test/obs-theme-parser-contract.test.js (inventory) | Deny-all gitignore hid new content; regex source assertions did not exercise actual preview behavior; test real rendering |
| timeline 6ce1cb9 | .meristem/LEARNINGS.md; cmake/linux/defaults.cmake; .github/workflows/build-project.yaml; src/source-action.h | SDK macro review, actual release package tests, private source canary, bounded UUID/type/action binding |
| hyperdsp c1a1186 | src/framework/dsp/realtime_snapshot.hpp; tests/verify-realtime-snapshot.cpp (inventory); .meristem/LEARNINGS.md | Three preallocated slots with pinned readers and single serialized publisher; bounded contention drops telemetry. Measured vs illustrative DSP models remain distinct; no arbitrary historical-fidelity claim |
| hypershader afab7b5 | src/ui/shader_builder_dock.cpp, native shader skill and data/shaders/OBS_SHADER_SYNTAX.md (inventory) | Use proper custom dock API, explicit reopen toggle, stop catalog watch on teardown. Theme/lifecycle and shader backend behavior remain separate; no claim that all visibility paths were tested here |
| obs-streaming-media 54aae70 | src/audio-handoff.hpp, src/playback-health.hpp, docs/architecture.md, ACTIVE_WORK.md; tests/audio-handoff-test.cpp/process-runner-test.cpp (inventory) | Safe cross-source handoff outside decoder lock, count and time budgets, generation/seek reset, measured clock health, bounded process runner, optional source procs. Specific 250 ms/5 s/2 s limits are project policy |
| live-latent-lab-sight-public a5912fc | src/core/sight_snapshot_v1.h; src/common/inference-health.hpp; src/common/backend-status.hpp | Versioned caller-owned topology, worker generation gate, actual backend status, monotonic successful-inference age/rate, error sanitization; no inferred model performance |
| live-latent-lab-sound-public a73d5c5 | src/framework/ring-buffer.hpp; src/framework/worker_recovery.hpp; tests/verify-ring-buffer.cpp and verify-rt-queues.cpp (inventory) | SPSC producer/consumer ownership and explicit overflow; recovery budget replenished only by healthy work |
| framerot-release 6690e5f | src/codec-worker.h; tests/test-mosh-worker.cpp (inventory) | One pending input/in-flight/result; no codec work on submitter; independent control mailbox; monotonic retry deadlines (commit) |
| emuLens-release b72651e | tests/test_vidicon_lifecycle_contract.py and test_safe_installer.py | Explicit single owner of shared feedback targets; isolated installer negative fixtures. These particular tests are static/synthetic, not actual GPU/installer target-OS certification |
| obs-urlsource 7978af5 | src/snapshot-api.h; ACTIVE_WORK.md; tests/snapshot-native-probe.cpp (inventory) | Bounded caller-owned copies, coherent age/sequence, no network in read, invalidation, refresh admission distinct from completion; in-process cooperation is not security isolation |
| obs-plugin-ci 1ae0245 | README.md, shared workflow, run-linux-caller.sh, native_caller.py and actual preceding starter qualification | Reuse existing build and audit engine; separate exact static receipts from runtime evidence |
| local embedded chat plugin 22941c53c | ACTIVE_WORK.md, host settings and native bridge test inventory | Embedded host owns lifecycle; one settings path, opt-in scoped bridge, trust/consent and separate real provider qualification. Local reference only; no implementation copied |

Related alternate development/release checkouts exist; their states are not
interchangeable. This pass chose the exact references above, not all branches
and historical duplicates. Current Unscene and HyperDSP working trees had
unrelated modifications; only HEAD files were read, no plugin modified.

## Promotion into the starter

- Existing 393dad2 logging, shared Linux caller, and actual module smoke
  cover parts of the guide already.
- Source packaging privacy now has a real CPack canary regression derived
  from Timeline; it executes on a generated disposable project and verifies
  public content survives. This is stronger than a regex on CMake source.
- SDK already supplies obs.hpp ownership wrappers; reuse them instead of
  shipping a duplicate universal RAII implementation.
- SPSC, coherent diagnostics snapshot, GPU resource wrappers, dock lifecycle,
  media state and optional producer/consumer profiles are candidates for
  future code-bearing archetypes. They have distinct ownership and failure
  semantics; no bulk copying or universal queue abstraction was accepted.
- Producer ABI definitions stay in their owners. Do not publish private
  integration code, embed third-party licenses implicitly or migrate existing
  callers without their contract-specific tests.

## Daydream OBS comparison (2026-11-30)

External reference: daydreamlive/daydream-obs, main inspected November 30
(current main f19ddd2d84e07d62b3fb18302934163d611c34c1). Relevant files:
src/daydream-framebuffer.c (write index can select a still-published slot,
resize frees storage without a reader lease guard), src/daydream-whep.cpp
(retry sleeps and teardown), src/daydream-encoder.c (found codec vs
successfully initialized device), data/nv12_to_rgb.effect (fixed full-range
BT.601), src/daydream-http.c (unredacted authorization header debug risk).
No upstream implementation copied; licensing not established. Transfer
only the failure mechanisms. Clock startup diagnostics validated in
Streaming Media c74705d; isolated sanitizer runner in obs-plugin-ci
df41373 catches actual UAF/UB/race canaries. No generic frame API or
cross-platform runtime claim.


## Lobster OBS scripting comparison (2026-11-30)

Reference: https://github.com/Sheepolution/lobster (user-supplied architectural
review and upstream API inspection). Transfer ownership, native property
introspection, exact placement identity and grouped transform writes; do not
introduce a Lua dependency or copy the framework. Timeline 28387a6 reproduces
and fixes an exceptional visitor leaking the owner reference using the
existing SDK RAII types. OBS Studio 32.2.0 libobs/obs-scene.c nudge_abs_values
establishes half-pixel position snapping for ordinary placements. Existing
native source actions, typed parameter automation, DSP smoothing, media
lifecycle signals and worker health contracts are preferred to parallel APIs.
The property and transform guidance describes mechanisms, not evidence that
every plugin or target platform implements them. Native integration
qualification remains project-specific.

## Runtime primitive promotion

- HyperDSP `de4536b41bc5a403e4b513e74a3f8fee096d7403`,
  src/framework/dsp/realtime_snapshot.hpp: adapted its sequentially
  consistent pinned-slot mechanism, bounded retries and diagnostic-drop
  policy. The portable visitor is noexcept and success means a lease was
  obtained; a copy-out method avoids retaining references.
- Live Latent Lab Sound public
  `24b78b3a16817eaad247d067b90a5a66f5db80c4`,
  src/framework/ring-buffer.hpp and worker_recovery.hpp: retained exclusive
  head/tail ownership, acquire/release publication and drop-new policy.
  Portable ring uses compile-time exact power-of-two usable capacity and
  generic trivially copyable owned blocks. Adapted the bounded three-attempt
  recovery policy without Sound's model-specific admission conditions.
- Live Latent Lab Sight public
  `a5912fcbb2424899d63699d3efc5cc7a852c40c2`,
  src/common/inference-health.hpp: adapted the worker-owned success/failure
  and steady-clock freshness distinction, with explicit times and no
  fabricated rate or hardware metric.
- Framerot release `6690e5f`, src/codec-worker.h: inspired the distinction
  between pending, in-flight and latest result. LatestMailbox is a new
  CPU-only SPSC atomic-exchange implementation, not a copy of Framerot's
  codec worker or an MPMC/GPU frame pool.
- Existing solid-source/video-dim graphics paths and actual SDK graphics
  APIs supply the small scope guards. OBS already supplies obs.hpp object
  ownership wrappers; no duplicate general reference-counting layer.

Read current sources; no changes to the originating plugins.

## Visual showcase extraction — 2026-12-10

EmuLens revision 694085e0e94248632c8ecc5d7015eb95951055b9,
tools/capture-showcase.cpp and .py: actual module loaded into disposable
libobs, supplied raw clip, raw video callback, warm-up, bounded capture,
PNG/WebP/contact sheet. Adapted the GPL capture runner to explicit
source/filter IDs and JSON settings, independent of the starter's
production build. Aftermarket revision
3f0b0c7d10b8980c29efa88c9d936e3eb941dd60,
tests/native/qt-commander-layout.py and December 3 screenshots:
private OBS profile/display, exact native object lookup, visible-state
checks and Qt Commander screenshots. Distilled into the UI skill lane;
no universal native-window automation or UI screenshot runtime added.

Fleet adoption baseline and remaining cross-repository candidates: [RUNTIME_ADOPTION.md](RUNTIME_ADOPTION.md).
