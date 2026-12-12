# Fleet runtime adoption — reconciliation baseline (2026-12-11)

Outcome sought: fix reusable native plugin mechanisms once, then propagate
qualified, revision-pinned source to independent consumers. This is an adoption
backlog and evidence receipt, not a claim that migrations have shipped.

## Existing ownership and observed baseline

- `myrqyry/obs-plugin`, `src/runtime/`, is the starter's existing canonical
  runtime suite. Inspected HEAD `59b8926902f5d202914c1637933482116667c610`;
  most recent commit touching that directory was
  `d987486fd63c13531a1fa6ad22dcbea055113f1a`. All 23 headers in Pluginarium
  matched the starter byte for byte. Do not create another runtime repository
  or declare Pluginarium the source of truth for these copies.
- `asset-worker.hpp` also matched Streaming Media Source byte for byte.
  Unscene and HyperShader shared a second hash; inspected diff and comparison
  after whitespace removal found formatting-only differences. The exact
  starter SHA-256 is `4fbf81dde933277fc0e1ed98fcae6f975e37b2a4378fb4f25eb3c50ca62d9084`;
  the formatted variant is `127e4c4ea92de6c3aeaa13bbbc139091ec160769f0bb96616bf6658ae5073da2`.
  Whitespace removal is NOT a general-purpose code-equivalence or integrity
  test. Use exact committed bytes for future pinned snapshots.
- `RealtimeSnapshot`: starter and Pluginarium match; HyperDSP is the source
  of the original mechanism, but its visitor returns a boolean, whereas the
  starter visitor is required to be noexcept and success denotes a lease.
  Preserve callback semantics using a consumer adapter if migrating. Neither
  telemetry mechanism is appropriate for guaranteed control delivery.
- `RealtimeHandoff`: HyperDSP `d7f4662` and Sound `6d75341` have the same
  tagged ownership pattern but different null semantics (HyperDSP ignores
  null; Sound publishes it). Verify call sites, desired reset/clear semantics,
  destruction lane, alignment and per-file grant before extracting. HyperDSP
  has a GPLv2 license file; Sound explicitly declares GPL-3.0-or-later.
  Do not assume an upgrade grant from an unmarked header.
- Existing source-vendoring precedent: Unscene owns shared-inspector;
  Aftermarket records commit/path/SHA-256 in `src/shared-inspector/origin.json`
  and refreshes via `scripts/sync-shared-inspector.py`. Renderloom owns shared
  Synapse contracts; Aftermarket snapshots them without module dependencies.
  `obs-plugin-ci` already owns common SDK, package and verification machinery.

## Adoption sequence (proposed, not implemented)

1. Runtime provenance: extend the existing committed-source snapshot pattern
   to starter runtime, initially AssetWorker in the four consumers above.
   Record source path, immutable revision, license and exact digest. Make
   drift checks deterministic/offline and update explicit; do not fetch moving
   branches or create mandatory plugin load-order dependencies. Avoid local
   formatting of vendored snapshots or explicitly isolate that policy.
2. RealtimeSnapshot and Handoff: preserve public caller contracts, add
   deterministic ownership/retirement, null/reset and contention tests; use
   the starter's existing portable test target and consumer adapters. Qualify
   real callbacks, destruction and sanitizers before migrating GPU/ML filters.
3. Review remaining runtime adoption against actual render/audio/worker lanes:
   graphics scopes, captured RGBA, worker wake/generation, CUDA driver/interop,
   epoch audio recovery, weak sidechain observation, frame/audio mailboxes,
   revision activity and value modulation. Keep GPU resources on their owner
   lane; do not substitute different queue/drop/clock policies just for reuse.
4. Separate platform and Qt families: inspect file-reader/archive and child
   process contracts before extracting portable components; review InitGuard
   identity, cross-platform behavior and recovery policy. Reuse theme icon,
   popup, motion, color, dock attachment and preset code only with verified
   Qt/OBS lifetime behavior and license compatibility. Keep UI host state in
   the consumer. Assign a single owner per family after source review.
5. Synapse interop: keep optional action/color/chat/media-health contracts in
   the existing owner layer, with compatibility adapters and real producer/
   consumer probes. Shared CI should absorb reusable staged GPU pixel probes,
   leak accounting, teardown checks, asset pinning and nested signing rather
   than a second CI engine. Verify target-specific package and license rules.

The later candidates are supplied audit leads; this pass did not establish
that their proposed consumers actually need each change. In particular,
process supervisors with different IPC/lifetime models must not be collapsed
into one API without demonstrating equivalent behavior. Keep public/private
checkout boundaries and original file grants. GPL-3.0-only and ELv2 material
must not be assumed compatible with GPL-2.0-only consumers.

## Verification and continuation

On the inspected starter checkout, `cmake --build build_local --target
 template-runtime-test -j 2` completed, and `ctest --test-dir build_local -R
 '^runtime-primitives$' --output-on-failure` passed 1/1. The existing test
covers AssetWorker latest-wins, fair slots, retries, cancellation and stop.
This was a current portable baseline, not consumer integration or sanitizer
qualification. No production plugin source or deployed module was changed.
No large new build tree was allocated due to constrained Linux disk headroom.
The next implementation slice is revision-pinned runtime propagation and
consumer qualification, not another generic starter library.

## Implemented first adoption slice (2026-12-11)

The maintainer-only tool is now tools/runtime-pins.py. Its test is
tools/test_runtime_pins.py. It uses the canonical local starter Git checkout,
not the current working-tree bytes or a network fetch. A consumer keeps
src/runtime/origin.json with a schema, repository URL, and per-header exact
commit and SHA-256. The path is always src/runtime/<header>. Existing source
license notices are retained byte-for-byte; the manifest does not invent an
SPDX grant for unmarked files.

Examples (run from the canonical starter checkout):

    python3 tools/runtime-pins.py check --consumer ../unscene
    python3 tools/runtime-pins.py pin --consumer ../unscene \
        --revision 59b8926902f5d202914c1637933482116667c610 \
        --header asset-worker.hpp

Use a full commit ID. For a new pin, bytes must already match unless a
reviewed exact current consumer digest is provided with
--baseline HEADER=SHA256. The baseline exception is for initial enrollment
only, not an override for later drift. The tool refuses dirty selected paths,
invalid manifests, mismatching source or consumer digests, and unrelated
source origins. It preflights all selected files before writes; replacement
is atomic per file, not a cross-file transaction. Review the consumer diff,
run its relevant tests, then commit source and manifest together.

Local fleet audit:

    for c in pluginarium unscene obs-streaming-media hypershader; do
        python3 tools/runtime-pins.py check --consumer "../$c" || exit 1
    done

Initial pins are all at starter 59b8926902f5d202914c1637933482116667c610:
Pluginarium 23 headers; Unscene, Streaming Media Source and HyperShader one
each. The latter two formatted variants (Unscene and HyperShader) are now
the exact committed starter AssetWorker bytes. Streaming Media and Pluginarium
had no header-content change. Unrelated consumer runtime files are not pinned
or changed. The starter generator does not inherit this maintainer-only tool.

Evidence: 8 CLI regressions against disposable Git repositories, 10 existing
generator tests and all 5 configured starter CTests passed. All 26 consumer
pins independently checked against the source commit. Pluginarium
runtime-primitives and Streaming Media async-image-source CTests passed;
Unscene appearance-test rebuilt and passed (actual async artwork/thumbnail
paths). HyperShader channel_image_worker.cpp passed C++17 syntax checking
against installed OBS 32.0.1 headers; optional FastNoise and module/GPU
runtime were not built or exercised. No full consumer suite, hosted CI,
install, or publication asserted. The fleet check is runnable locally but
not yet wired into shared hosted CI. Next: integrate a shared CI digest gate
with offline consumer checks and explicit revision qualification, then
reconcile Snapshot and Handoff API/ownership semantics as described above.

## Real-time ownership handoff and CI gate (2026-12-11)

The starter now implements RealtimeHandoff in src/runtime/realtime-handoff.hpp
using its own LatestMailbox three-slot index-exchange protocol and owning
unique_ptr slots, not copied pointer-tagged code from either legacy header.
A new publication reclaims the acquired publisher slot; consume only exchanges
indices and returns the consumer-owned pointer. NullPublication::ignore
(default) preserves HyperDSP behavior; NullPublication::clear preserves
Sound's null-as-clear contract. Existing Sound NAM and resonator loaders
actually publish non-null Prepared objects including bypass/failure states.
The independent implementation carries GPL-2.0-or-later; the legacy HyperDSP
header's exact upgrade grant remains unconfirmed. No relicensing of legacy
code implied. Borrow lifetime ends at the next consume; producer/consumer
must each be serialized and stopped before owner-thread destruction. GPU
resources still require the correct teardown context.

The maintainer pin CLI now accepts explicit --add for missing selected
headers, with no-overwrite publication and preflight. 10/10 CLI tests passed.
Starter runtime RED missing header; GREEN 20,000-packet two-thread ownership
and destruction test, both null policies, and all 5 configured CTests.
Shared CI now has an offline local digest gate (see obs-plugin-ci history);
published caller pins are unchanged. Its required option protects against
manifest removal, but it does not authenticate upstream commits or ensure
all potentially reusable headers have been enrolled.

### Consumer adoption receipt

HyperDSP and public Sound now pin the exact header at starter
2999d1ae60e5e741fd6cf522bfcf4af1fb7fdd20 (SHA-256
4da6545a4e2c5e09c234d43fe45d9d8fd95c75e090cd104b9d1fe068a4a71f02).
Their compatibility aliases preserve their original type names and null
policies. All 28 current consumer pins in six repositories checked against
their canonical revisions; the shared CI preflight also passed on all six.
HyperDSP 50,000-object lifetime regression and Sound threaded null-clear
regression passed normal, ASan+UBSan+leak detection and TSan runs. HyperDSP
full configured module rebuilt, selected actual libobs/engine tests passed
7/7 including catalog fixture setup. Sound's model-free regression was
wired into its preview verifier, and neural-resonator-filter.cpp passed
syntax checking; optional NAM dependency/model-backed path was not rebuilt
or exercised. No full consumer suite or hosted qualification in this slice.
No installed binaries changed and no pushes. Next: reconcile RealtimeSnapshot
visitor semantics and actual callers; qualify the shared CI revision before
changing remote workflow pins.

### Snapshot consolidation (2026-12-11)

Canonical RealtimeSnapshot now has visit_if, returning the predicate result
and using conditional noexcept; strict visit/read preserve prior noexcept
lease-acquired behavior. Both use a single pin/acquisition loop with RAII
release, including predicate rejection and exception unwinding. RED missing
predicate API; GREEN starter portable and OBS audio targets rebuilt, all
5 configured CTests passed. HyperDSP wraps the canonical type with its
original by-value predicate visitor; this preserves stale/epoch-mismatch
rejection rather than reporting those telemetry frames available. All four
current payload types compiled under the stricter default-constructible
contract. Existing HyperDSP regression extended before migration, passed
old/new, including 100,000 publications and four concurrent readers,
ASan+UBSan+leak detection and TSan. Rebuilt full configured module and
passed 6 targeted native tests (snapshot, graph monitor, vocoder, surround
2/6/8). Pluginarium updated the existing snapshot pin; rebuilt both runtime
and OBS audio tests, 2/2 passed. All 29 pins across six consumers checked
against exact source revisions. No full consumer test suite, publication,
hosted qualification or install asserted.

Next: Sight initialization guard. It is POSIX-specific, and its only
confirmed public Sight caller is the RTMW GPU tracker. Inspect single-use
lifetime, durable marker/retry identity and existing caller admission
before exporting to other GPL-compatible repositories; do not copy it into
the GPL-2-only starter or presume Windows compatibility. No guard changes
were made in this slice.

### Initialization guard qualification (2026-12-11)

Sight retains ownership of src/common/initialization-guard.hpp (GPL-3.0-only,
POSIX). Commit e438d31e0dd4bea7b43917b7df9f744b1b38acac fixes repeated-begin
descriptor loss and failed-attempt lock retention. New required model-free
CTest exercises real process exit and exact retry, and two configured real
RTMW GPU model tests passed. Full Sight module rebuilt; two OBS integration
probes were blocked by a concurrent Jeveration initialization lease. See
Sight RELEASE_STATUS.md for details. No second concrete InitGuard consumer
has been established, so no speculative vendoring or change to its license
was made. The separate cross-plugin GPU admission protocol is already used
by Sight, Sound and Soma; Sight currently has the narrower API while Sound
and Soma support shared observation and pressure. Reconcile actual lease
contracts and provenance before unifying that protocol, or proceed with
subprocess lifecycle extraction. Existing pins and build contracts remain
unchanged. No push or installation.

### Shared GPU admission (2026-12-11)

Canonical Sight commit 5bca83d05a50513774c6aa2d070ca797adff5b6f
owns the GPL-3.0-only POSIX protocol (src/common/gpu-init-admission.hpp).
SHA-256 d602849ad47f0efd117cf1ea7c8b713b7438b2d782dd9aa0f116ecd542fbee68
matches Sound and Soma byte-for-byte. Their adjacent origin receipts
identify the source commit and exact digest; Sound also pins the shared
model-free test. This is distinct from the starter's GPL-2-family runtime
pins and is not yet covered by its shared CI digest gate. The existing
two v1 lock filenames and contention semantics remain. A held lease
rejects a request for a different mode/inode; same-kind retries remain
idempotent. Actual caller review found no intentional mode switching
without release. RED observed false exclusive acquisition from a shared
observer in Sound. GREEN fork-based and observer/pressure regressions,
Sight 4/4 targeted CTests plus 2/2 previously blocked OBS receiver/router
probes, five CI contracts, rebuilt Sound RVC/streaming RVC/DAC44 module
and 8/8 configured tests, rebuilt Soma managed/admission tests and module,
27/27 existing Soma CTests (other test executables not explicitly rebuilt).
No live model/audio quality assertion, Windows support, hosted CI, push
or installation. Next: subprocess lifecycle candidates, retaining each
worker's cancellation, readiness, ownership and shutdown contracts.

### POSIX subprocess lifecycle (2026-12-11)

Starter 92de209f1ec6a4743ec5d5e99e4485bf6f448813 introduces independently
authored GPL-2.0-or-later posix-child.hpp, with explicit exclusive ownership
of a spawned child, nonblocking status/reaping, direct-child graceful
shutdown and dedicated-group cancellation. No spawn or transport policy
was copied from GPLv3 consumers. Worker/control lane only; no external
reaper, SIGCHLD auto-reap or concurrent caller. Group stop verifies the
unreaped leader via waitid(WNOWAIT), signals its dedicated group before
reaping; no cleanup guarantee for arbitrary descendants after normal poll
has reaped the leader. Grace periods are bounded, but final kernel wait
after SIGKILL is not a hard deadline.

RED missing API; GREEN actual child exit status, already-reaped ownership
loss, stubborn child escalation and Linux subreaper fixture with exited
group leader and surviving descendant. All 6 configured starter CTests,
10 generator tests and source package privacy test passed. HyperDSP
scanner/speech, Sound StemManagedWorker and Sight neural-render transport
pin identical bytes. HyperDSP full module rebuilt and 5/5 selected tests
passed, including actual retro speech and LADSPA OBS paths. Sight module
and neural residual transport fixture rebuilt, CTest passed. Sound
managed-worker actual subprocess/socket, cancellation, scratch cleanup
and stubborn-child stop test passed and is now in source-preview CI;
neural-resonator translation unit syntax checked. Existing RVC/DAC44
configuration had no work to rebuild and its 8/8 passing CTests do not
qualify the changed stem/tts/neural worker features. All 32 header pins
across seven consumers verified. No full consumer suite, live inference,
Windows/macOS run, hosted CI, publication or install.

Qt-based streaming resolver and Soma event-driven QProcess management,
Sound importer progress/output and other bespoke runners remain separate
pending contract-specific extraction. Next consolidation target: audio
and video pipelines (SPSC epochs, mailboxes and weak sidechain ownership).

### Fixed and dynamic SPSC queue adoption (2026-12-11)

Starter e84974a1184c25b0482bfeb2de9265cdb5878f46 shares one SPSC
storage/cursor algorithm between inline full-capacity SpscRing and
construction-allocated DynamicSpscRing. The latter independently
implements Sound's existing power-of-two-minus-one capacity and minimum
one sample policy. Both retain single-owner cursors, partial prefix
writes, exact all-or-nothing publication, consumer discard and stopped
reset. Diagnostic available is not a reservation; inconsistent third-lane
cursor observations outside capacity report zero. No audio-path allocation
or new lock is introduced. Stereo/stem multi-plane queues and epoch/delay
policies were not collapsed into scalar queues.

RED missing runtime-sized API; GREEN starter 6/6 CTests and generator
10/10. Pluginarium existing fixed and real OBS audio targets rebuilt
2/2. Sound compatibility adapter exercised nine freshly compiled
regressions: ring-buffer (250k samples), rt-queues (C++ heap guard),
DDSP pipeline/recovery, classifier capture, Demucs, DeepFilter transport,
RVC recovery/window. Concurrent ring passed ASan/UBSan/leak detection
and TSan. Sound configured RVC/streaming RVC/DAC44 module rebuilt and
8/8 configured tests passed. HyperDSP OpusSpsc now adapts inline
SpscRing; explicit noexcept default constructor for its nested Block
preserves initialization and satisfies the existing type trait. Full
configured module and async test rebuilt; three selected Opus async,
BWE async and actual OBS async tests passed. All 34 starter header
pins across seven consumers verified.

Remaining: paired planar queues, epoch coordination extraction,
Unscene multi-reader frame leases (not a SPSC latest mailbox),
Streaming Media time-bounded drop-oldest handoff, and HyperDSP weak
sidechain source lifetime. Keep their distinct policies and verify
consumer paths rather than force the same queue everywhere. No full
consumer suites, live inference/listening, cross-platform, hosted CI,
push or installation. Disk headroom approximately 3 GB.

### Planar audio queues and paused-generation handshake (2026-12-11)

Starter b3c988f4b5a39bdc9a09ae4bea262b4e50e6f566 introduces
planar-spsc.hpp (GPL-2.0-or-later): runtime exact frame capacity,
preallocated planar storage, common publication cursor for every channel,
whole-block admission, synchronous leased read spans and consumer-only
discard. Cursors cycle modulo twice capacity rather than using arbitrary
capacity modulo a wrapping machine word. Zero capacity remains disabled.
Sound StereoSpscQueue and StemBatchQueue adapt this independently authored
primitive, keeping 2/4-stem layouts, raw plane order, muted-stem skip and
mix order. Null raw outputs now reject without consuming the batch.
No copies of Sound's GPLv3 implementation into starter.

Starter 9633fb0a0983e35d7e2ead7beb9c3d800cc2adbe adds
audio-epoch.hpp, independently expressing the odd-active/even-paused
handshake. Zero permanently disables the pipeline. Explicit initial
acknowledgements preserve classifier's paused startup and DDSP/RVC/stem
already-acknowledged startup. Stale faults cannot retire a new epoch.
The caller still owns the queue discards, model resets and wet/dry timing.
Sound ClassifierCapture, FixedDelayMonoPipeline and BasicLiveStemPipeline
adopt this pin. DeepFilter's continuously increasing (not odd/even)
generation remains separate. No epoch reset or scheduling guarantee added.

RED missing APIs; GREEN all six configured starter CTests, ten generator
tests and source package privacy test. New planar tests cycle arbitrary
capacity, exercise exact full/partial rejection and 100,000 synchronized
two-plane values; extracted exact focused tests pass ASan/UBSan/leak
detection and TSan. Sound heap-guard regression now includes 500 cycles
each of four- and eight-plane batches, raw/mix coherence and null-plane
rejection. Twelve freshly compiled Sound regressions passed after both
migrations: rt-queues, DDSP pipeline/recovery, classifier capture,
stem recovery/live pipeline, RVC recovery/window, wet blocks, RAVE
pipeline/context and RT wake. Configured RVC/streaming RVC/DAC44 module
rebuilt and all eight configured CTests passed. Added stem live pipeline
to existing source-preview verifier; shell syntax passed, hosted CI not
run. All 36 header pins across seven consumers verified. Optional live
stem, classifier and DDSP model paths not rebuilt or live-qualified.
No install, push, cross-platform claim or new latency benchmark.

Next: Unscene's multi-reader frame lease and Streaming Media's bounded
drop-oldest audio handoff. Keep producer/consumer and ownership contracts
distinct from SPSC. Weak source tap extraction follows.

### Multi-reader video leases and weighted audio handoff (2026-12-11)

Starter 9dd74602b6aac537ec6889e492248fa262c53a97 independently
implements GPL-2.0-or-later leased-mailbox.hpp and weighted-handoff.hpp.
Unscene FrameMailbox now delegates slot ownership to LeasedMailbox:
two slots, immutable strong reader leases, nonblocking try-lock reads
and writes, reject while both slots are occupied, control-lane clear.
No SPSC assumption, no allocation-free video claim. Reader access must
remain covered by a strong lease; no retained raw pointers or weak_ptr
resurrection after releasing that lease. Actual OBS allocation, supported
formats and copy remain with Unscene.

Streaming Media delegates queue synchronization and budget accounting
to WeightedHandoff. Its policy remains 16 pending packets, 250000 us
queued time, 8192 frames per packet, drop oldest, generation rejection,
owned PCM, missing-channel silence and cumulative overflow telemetry.
A single worker owns the in-flight item outside the queue and lock.
Reset does not cancel an in-flight item; the source-level generation
check remains. Close wakes the worker; owner joins before destruction.
Both primitives are distinct from lock-free audio SPSC.

RED missing API; GREEN all 6 configured starter CTests, 10 generator
tests and source package privacy test. Exact focused fixture passes
ASan/UBSan/leak and TSan. Unscene module and native linked-video test
rebuilt, 23/23 configured CTests passed: actual libobs frame copies,
BGRA lease retained across NV12 geometry change, multiple readers,
saturation, clear, registration and save/restore. Streaming Media
module, frontend-independent core module and audio-handoff test rebuilt;
13/13 configured CTests passed. Blocked sink tests independently verify
time and count budgets, zero-fill, stale generations and close. Other
unrelated test executables not rebuilt. All 38 header pins across seven
consumers verified against committed source. No live provider playback,
live dock/active-output, cross-platform or hosted CI qualification.
No publication or installation.

Next: HyperDSP weak sidechain source lifetime, then shared Qt utilities.

### Weak OBS audio tap ownership (2026-12-11)

Starter baf53e7e23a45151d375ccdc93e44fcff602b01f adds independently
authored GPL-2.0-or-later weak-audio-tap.hpp, an explicitly libobs-aware
adapter rather than a portable queue. Control/worker lane serializes
attachment, temporary strong references and detach. Weak source expiry
is not quiescence: when a source is already dying, retain callback context
until its destroy signal confirms retirement. Normal detach removes the
capture and signal callbacks before releasing the weak reference. Removed
sources are gated. Destroying an attached binding is a contract violation
and terminates rather than silently leaving a dangling callback; existing
owners explicitly detach/retry before destruction. No hard deadline on
host destruction or callback drain.

RED missing API; initial native fixture failed because it used a private
source and assumed immediate deferred destruction; corrected public source
fixture and explicit retirement polling. GREEN all six starter CTests,
ten generator tests. HyperDSP module/external-sharing executable rebuilt;
four selected CTests passed including real graph and LADSPA graph source
destruction/fallback. Sight Live2D replaces persistent strong source
ownership with this same binding; preserves RMS and articulation policy.
Module and smoke rebuilt, 4/4 selected tests passed (Haru/Mao actual
Cubism renderer, existing animation/intake). Mao verified mouth motion,
source destruction without explicit removal, expiration and neutral
fallback. All 40 header pins across seven consumers verified.
Soma's finite explicit recording, Streaming Media's owned decoder child,
and other source taps retain their different lifetime policies. No full
consumer suite, cross-platform, hosted CI, live installation or push.

Next: shared Qt utilities, starting with actual duplicated icon tint
and popup placement contracts; preserve Colorway's role as theme owner
and Unscene's existing shared inspector provenance.

### Shared Qt Colorway glyph registry (2026-12-11)

The two plugin registry readers were already GPL-3.0-or-later derivatives
of Aftermarket's implementation. Preserve that boundary: Aftermarket
4bff6b88a189d152681645605d8b498248ac689e owns the canonical
src/shared-qt/plugin-theme-icons.hpp, not the GPL-2-family starter.
Unscene vendors the exact committed header with independent origin
receipt and source/digest check. Both wrappers retain their namespaces;
Aftermarket's persistent model decoration binder remains local.
Colorway remains owner of the optional registry and icon assets.
Versioned source ID precedence and missing/invalid version fallback
are shared. Cache keys are common, content identity and DPR-aware;
oversized dimensions rejected before integer rounding. No plugin
link dependency or custom QIconEngine.

RED missing versioned-source API; GREEN Aftermarket targeted Qt tests
3/3, both native modules rebuilt, Unscene configured suite 23/23 and
fresh versioned-source/2x tint regression. Translucent fixture corrected
for Qt premultiplied-alpha rounding. Real isolated Aftermarket OBS
palette probe in Gruvbox and RosePineDawn.Pine confirmed source/filter/
stock colors at startup and after live palette updates; both exit 0.
Unscene provenance check passed and deliberately modified disposable
snapshot rejected. The 40 existing starter runtime pins remain a
separate inventory; one new GPLv3 Qt snapshot is not counted in that
gate. No live Unscene UI probe, full Aftermarket suite, cross-platform,
hosted CI, install or push. Preserve concurrent untracked repomix output.

Next: shared popup geometry (common clamping, distinct anchor policies),
then shared motion, text elision and other verified UI duplication.

### Shared Qt popup geometry (2026-12-11)

Aftermarket 211c29a268805b61cc9fe1a37c46ff372fb44837 adds canonical
GPL-3.0-or-later src/shared-qt/popup-geometry.hpp, pinned byte-identically
in Unscene. Both consumers share global logical-coordinate size fitting,
clamping and positive/negative side choice; Aftermarket command center
shares anchoredPopup itself. Preserve distinct policies: Aftermarket's
client-area overlapping native picker and centered command popup;
Unscene's row-relative dock picker prefers the larger horizontal side,
retains decorated-dialog insets and vertical fallback. Screen selection,
transient ownership and native modality remain with callers. Reject
invalid work in native picker, handle tiny screens and exact-fit edges.

RED missing API; GREEN both modules and affected test targets rebuilt.
Aftermarket 3/3 selected Qt tests, Unscene configured 23/23. Actual
isolated X11 OBS Aftermarket command center 28/28 (including dialog
transient and host screen), popup dismissal 14/14 (including outside
click and native create), Unscene/Aftermarket picker integration 6/6
(actual thumbnail pixels, inactive lease release and program unchanged).
All three OBS probes exit 0. Unscene log contains host/third-party
shutdown diagnostics, not diagnosed as part of this work. Synthetic
negative/stacked geometry is not a physical multi-monitor qualification.
Two Qt snapshots verified against exact Aftermarket commits; 40 prior
starter runtime pins remain separate. No full Aftermarket suite,
hosted CI, cross-platform, install or push. Concurrent Aftermarket
loudness commit and untracked Repomix output preserved.

Next: compare existing motion helpers and text elision contracts, then
dock recovery/attach and other shared Qt candidates as supported.

### Shared Qt elapsed-time animation budget (2026-12-11)

Aftermarket fbed9980107a94afba716b2a581ac445815d5ddc owns
src/shared-qt/motion-budget.hpp (GPL-3.0-or-later), exact snapshot in
Unscene. Preserve the original Aftermarket default 33 ms budget and
normalized progress; allow explicitly chosen interval and reset.
Unscene uses 16 ms for reveal/inspector/reorder geometry, not for
paint-only hover/glyph animation. Qt easing, duration, explicit initial
geometry, finish and reduced-motion handling remain owner policies.
Suppress stopped-animation configuration callbacks; reset budget before
each new run. No cross-plugin runtime dependency.

RED missing reset API; GREEN rebuilt Aftermarket module and motion
test; 1/1 selected CTest. Actual OBS panel probe 3/3 exit 0, five dock
resize events collapse, seven expand, zero preview resize events
in both, max sampled heartbeat gaps 12/9 ms in that run (not a
comparative benchmark). Aftermarket module build includes concurrent
working-tree changes from separate activity; only motion paths committed.
Unscene rebuilt module and motion/row/theme/inspector targets, 23/23
configured CTests passed, unrelated executables not rebuilt; new
reversal and 1 ms endpoint checks passed. Actual isolated source tools
38/38 exit 0, including picker/row actions and unchanged program.
Three Qt snapshot headers verified against exact source blobs.
Text elision reviewed: Aftermarket's app-level ownership/restoration
and Unscene's local custom label paint differ; both already use Qt
font metrics. Do not extract a pointless wrapper or silently force
global middle-elision onto standalone Unscene. A future opt-in
compatibility bridge can be separately scoped. Next: compare dock
attachment retry and recovery. No install, push, hosted or
cross-platform qualification. Preserve concurrent Aftermarket edits.

### Dock attachment/recovery review (2026-12-11)

Aftermarket DockAttachRetry and EmergencyRecovery are not duplicated
across the inspected peers. Do not force foreign docks into its
late attachment or global recovery-marker policy. Aftermarket
b4bd16ac77e90e682e2088354cdb3431f9c1229c fixes concrete cancellation
and reentrancy bugs in retry lifecycle; disabling mixer backside
cancels pending retry before searching for a dock. Guard against
object destruction during callback and retain stateful callable
identity; canceled attempts do not rearm. No claim of preempting
in-flight attachment work. RED actual canceled-success regression;
GREEN two rebuilt retry/recovery CTests, final rebuilt Aftermarket
module and actual isolated mixer flip 11/11, exit 0. No native
late-dock-disable fixture, hosted/cross-platform, install or push.

Follow-up: starter and Pluginarium already implement early native
dock registration and EXIT-before-frontend-teardown removal. Soma
uses a similar independent lifecycle with runtime shutdown.
Unscene currently stops on EXIT but unregisters save/event callbacks
and removes the dock in module unload; Streaming Media shuts down
on EXIT and marks registered false without explicit callback
retirement. HyperDSP creates Effect Builder on FINISHED_LOADING and
removes its registered event callback later on unload. These are
ownership/timing discrepancies, not justification for a single
generic recovery system. Next inspect host ordering and qualify
consumer-specific EXIT cleanup, then audit Synapse contracts.
Previous Unscene isolated log had unattributed frontend API shutdown
diagnostics; do not claim all are caused by Unscene. Preserve early
registration for layout restoration, user visibility, source
registration and normal host shutdown. Three shared Qt snapshots
unchanged; concurrent Aftermarket work committed separately.

### Synapse integration map reconciliation and Framerot source actions (2026-12-11)

User-provided ecosystem map supersedes the order of the next integration
pass, not the verified implementation state. Current inspection:
Timeline already publishes audience envelope and music intent; Renderloom
owns those ABI headers. HyperShader audience worker, Crowd Glow and
musical transport/intent reader/routes are implemented (existing
audience-modulation.md records 14 and 37 native checks respectively).
HyperDSP has external audience routes and OBS regression coverage.
Streaming Media publishes next and auto-advance source actions; Sound
publishes TTS, Vocal Synth and Neural Resonator actions. Do not implement
these again from stale audit descriptions. Existing tests/docs are not
fresh qualification of every peer. Framerot and emuLensFX did not have
Timeline audience/music consumers in the inspected source. Sight already
has matte producer contracts and HyperShader consumption. Sound has
YAMNet provider/client source but registration/qualification and actual
visual consumers require inspection. Preview Ink/Soma/Timeline exchange
remains unqualified. Preserve the native dock lifecycle follow-up.

Framerot d8732e43bbde475baaa97a75d1307dae11dcd8bf now implements
mqr_source_actions_v1/mqr_source_action_v1 with three bounded IDs:
hold-reference, release-reference, reset-codec. Same transient
hold/reset flags consumed by existing renderer; no settings update,
new queue or mandatory peer. Track weak parent via filter_add/remove,
not obs_filter_get_parent outside documented callbacks. Reject disabled,
removed, detached and private-parent targets; unknown/missing IDs
refused. Consumers remain responsible for live UUID/type/parent and
collection validation. Admission not completion; repeated transient
commands may coalesce. Randomize remains explicit settings authoring.

RED existing module failed new detached/manifest fixture. GREEN rebuilt
module and both landscape/portrait real libobs OpenGL executables.
Final configured suite 19/19, other existing targets not freshly built.
Optional tests/verify-timeline-actions.sh compiled against actual
Timeline source-action.h at 9554dac97d022ee93215d6fc44d6703512ae4794,
with installed Qt6Core and libobs 32.0.1; actual provider discovery,
UUID encode/decode and dispatch, rename stability, stale label and
detached refusal, reattach succeeded. Native 256x144 render 132/132
nonblack, 123 changed samples. Initial pkg-config C flags failed C++
compile; corrected to explicit installed SDK header location and libs.
No actual Timeline editor/transport cue playback, Aftermarket/Soma/
Unscene UI action discovery, hardware or hosted/cross-platform claim.
No installation or push.

Next: complete and qualify Timeline normalized audience/music modulation
in emuLensFX and Framerot, check actual HyperDSP music-route coverage,
then opt-in Sound classifier, Sight mask and annotation seams. Keep
provider timestamps and privacy scope, no render/audio-lane module
resolution; reuse existing readers instead of inventing new ABI.

### Framerot Timeline spectral modulation (2026-12-11)

Framerot 211d5cce2fe0235cf6e034048878407bc5668822 adds optional, default-off Timeline audience energy
and eight authored music-intent signal choices, one target spectral
band and signed -200..200 modulation amount. Active only in Instrument
with compressed packet layer enabled. Reuses one outstanding existing
off-render OBS task per filter, 33 ms polling and settings-generation
guard. No provider pointers retained. Exact Renderloom ABI snapshots
at e1c41939f6818d8fd0da335bc6a6c046aa59251f with per-header digest and
origin receipt; not a new ABI. Audience 750 ms freshness, music <100 ms;
missing/invalid/future/stale inputs restore manual/HyperDSP base.
Apply the bounded HyperDSP route first, then the signed Timeline offset
to one band, clamped -100..200. Saved manual controls remain unchanged.
No source UUID needed for Timeline. No chat identity, additional
analyzer, mandatory dependency or sample-accurate timing claim.

RED actual libobs fixture failed new late-loaded-provider routing.
GREEN rebuilt Framerot module, route executable and isolated Timeline
ABI fixture. Audio and Timeline routes passed, including late provider
load, audience and accent, independent/combined HyperDSP, signed amount,
clamp, stale/NaN/unavailable/refusal recovery, invalid selection,
zero depth and preserved saved values. Final configured suite 20/20
under software OpenGL; unrelated executables not freshly rebuilt.
The fixture exports the real ABI in a test module named timeline, not
the production Timeline module. Actual armed Crowd Conductor and
authored cue playback driving Framerot remain unqualified, as do
emulens adoption, hardware/hosted/cross-platform tests. No install/push.

Next: emulens route adoption using its existing off-render audio/optics
polling and separate target policy, then actual Timeline audience and
music producer integration probes for both visual consumers. Do not
reinterpret fixture success as production peer qualification.

### emulens Timeline optics (2026-12-11)

emulens aa6875afb85e9156f8ac51b5fd2b513a8cf8ebc2 consumes canonical Renderloom audience/music snapshots,
same pinned ABI as Framerot. Existing single control task and generation
guard; Off default; independent signal selection and strength 0–100%.
Add normalized Timeline level to HyperDSP onset, cap at one; existing
Handheld, Starburst and Vidicon policies unchanged. No dependency on
audio UUID or Timeline installation. 750 ms audience and <100 ms music
freshness. Native fixture late module load, fallback, combined saturation,
saved manual values and actual rendered pixels verified: 2381/11904
changed pixels and Vidicon 121761 RGB sum versus 0. Existing audio route
passed. First full run failed because old native probe used stale private
lens_data offsets; rebuild fixed it. Full configured rebuild, 57 pass,
one optional Python integration skip, zero fail. OBS 32.2.0 software GL.
No real Timeline producer or hardware qualification, install or push.

Next: actual production Timeline Crowd Conductor and music intent
producer qualification driving both emulens and Framerot; keep fixture
coverage separate from producer integration. Then inspect HyperDSP
music route and opt-in Sound classifier.
