# Current state (read this first)

As of 2026-12-15: starter is locally qualified on Linux OBS 32.2.0
(headers 32.2; default build is feature-empty, so the module is the
minimal template). Hosted/shared-CI pins exact OBS 32.2.0 and 33.0.3;
legacy upstream 31.1.1 path retained. CMake reports the selected libobs
API and enforces `STARTER_MIN_LIBOBS_API` (derived from buildspec
obs-studio major.minor, default `31.1`) under
`STARTER_STRICT_LIBOBS_FLOOR=ON`, which requires exact header-floor match
for release builds; README explains the two-pin story and
`tests/test_libobs_version_gate.py` guards drift without duplicating pin
literals. The generator warns about untracked inherited template files
and excludes template-only EVALS coverage. Runtime primitives include
deterministic model-property tests for rings, planar queues, mailboxes,
weighted handoff and snapshots.
Local pytest run: generator/manifest/version-gate/evals tests pass;
`test_native_adapter.py` skips cleanly without `OBS_CI_ENGINE_ROOT`.
Open: hosted run at current HEAD, native Windows/macOS qualification,
independent skill-agent evaluations (designed only in
`skills/EVALS.md`). Older dated checkpoints below are historical
evidence, not current instructions.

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

## First composable native starter features

Generator accepts repeatable --feature audio-gain and --feature solid-source;
buildspec.json starter schema version 1 selects a unique known feature set.
CMake independently validates the manifest and compiles only chosen features.
No Qt/model dependency or default registration was added. IDs are
module-scoped and must stay stable after distribution. Gain uses lock-free
atomic scalar publication, finite/clamped dB control and planar samples,
not a limiter or clickless automation. Opaque solid source uses a coherent
color/size snapshot, OBS solid effect and graphics state restoration.

Generator acceptance failed before implementation (unrecognized --feature).
Native harness initially exposed OBS-added audio source flags and missing
matrix/blend initialization; fixed the harness against real host behavior.
Actual libobs 32.0.1 and pinned 32.2.0 tests passed minimal, audio-only,
solid-only and composed module builds and staged installs. Gain test sends
stereo samples through libobs filter/capture (unity, boost, cut, bypass,
clamp and removal); video test checks every pixel of two known colors,
deferred OBS settings update, size clamp and defaults using Xvfb/llvmpipe.
The absent feature is not registered or compiled. Five invalid manifest
cases are rejected during CMake configure. Shared Linux caller now runs
this real matrix in addition to five generator tests, one source privacy
test, three native CTests, staged load and ELF/archive checks.
Pinned engine checkout used an isolated dependency snapshot because the
primary checkout advanced concurrently; Rust engine sources were unchanged
and the previously built pinned engine executable was reused. Qualification
log /tmp/obs-starter-archetypes-pinned.sp5GEo/qualification.log, package
SHA-256 b3775615904e991fb64f1679c15f095f43c797f00c7e3a1bd07885b2511c3d6e.
No live OBS changes, hosted dispatch or Windows/macOS qualification.
Next feature candidates: deterministic video filter and optional native
dock; expand feature manifest, real behavioral probes and staging together.

## Native SDR dim filter and relocated SDK test qualification

Added independently selectable video-dim (0..1 linear SDR RGB multiplier,
module-relative effect, preserved alpha, unity and missing-effect passthrough,
HDR bypass policy). Graphics resources owned by the filter; effect compile
and parameter validation in the graphics context, bounded atomic setting
publication, color-space-aware begin/end. Native tests render opaque known
red through an actual attached filter: default/full red, half linear encoded
as 187/188 sRGB (one code-value rounding tolerance), black, disabled,
settings clamp, detach, plus staged missing-effect fallback. Initial shader
compile failed because GLSL reserves input/output; corrected the identifiers.
Transparent and HDR pixel behavior, hardware and non-Linux backends have
not been qualified.

Feature matrix now covers all eight subsets and verifies exact compiled
sources, absent registration, three CTests and actual installed module
behavior. The OBS 33 SDK was relocatable but baked-in libobs graphics
data lookup failed in the original test cwd. Test configuration now
selects the exact SDK prefix as the working directory and verifies the
resolved default.effect, including staged test execution. Mesa disk
cache disabled only in isolated tests after an observed cleanup race.
Full eight-subset matrix passed actual OBS 33.0.3 with local FFmpeg 8.1.3
loader paths; full pinned shared caller passed OBS 32.2.0, five generator
tests, source privacy, invalid feature manifests, all eight configurations,
three base CTests, staged load and archive inspection. Logs:
  /tmp/obs-starter-dim33-qualified.kAjLrC/matrix.log
  /tmp/obs-starter-dim32-qualified.21355t/qualification.log
32.2.0 minimal package SHA-256
1034226d7f2e7e4441c1b1bb416b0eff44cad7f8e7d0f10c892b232c37e5b31d.
OBS 33 feature matrix was not a full hosted or shared caller qualification.
No live OBS installation, push or hosted run. Next: native optional
Qt/frontend archetype and actual isolated desktop visibility tests;
remaining shared CI/installer and full metadata schema work still open.

## Fourth composable feature: native Scene Inspector dock

Added native-dock, requiring matching frontend SDK and Qt6 Widgets only
when selected. Plain Qt content inherits host style/palette/font, shows
the real current program scene name (plain text), updates on frontend
events and exposes manual refresh. The module is inert in a headless
libobs host. Register during module load before OBS restores layout;
OBS owns QWidget content on successful add_dock_by_id, creates the outer
dock and native Docks toggle, and saves layout. No forced visibility.
Remove callback and dock on EXIT before frontend API invalidation.
OBS 32.2.0 source confirms the ordering and ownership; the portable
engineering guide and native-dock skill now distinguish layout registration
from FINISHED_LOADING scene-dependent initialization.

Generator regression was red before adding the new feature. Real Qt
widget probe checks inherited palette, word wrap, plain text, refresh,
constrained layout and close/reopen. All sixteen feature subsets passed
pinned shared Linux OBS 32.2.0 qualification, including direct ELF
dependency checks (Qt and frontend only for native-dock), eight Qt tests,
installed libobs probes and required base tests. Source privacy and
package inspection passed. Log:
  /tmp/obs-starter-dock32.qGPh1x/qualification.log
Package SHA-256 e9dcfbe51a1d0d78bd2ad5c058f4d2ff995460c2b23b81d34f6e29eb0d7dbfb8.

Actual installed OBS 32.2.0 desktop qualification added as explicit
tests/verify-dock-host.sh plus test-only companion module (not installed
with plugin). Xvfb, bwrap read-only root, isolated config/runtime, limited
bundled module allowlist, software graphics and isolated network.
Fresh hidden dock, native toggle and real program scene update,
close/reopen, docked open layout restored on launch two, closed layout
restored on launch three, and clean normal module unload in all three.
Initial exploratory run reached passing UI receipt but timed out at
host shutdown; subsequent test used bounded software render threads
and deferred close. Exact cause of initial host stall not established.
Final standalone script reproduced all three normal exits:
  /tmp/obs-starter-dock-host.W8UnBj/{fresh,restore-open,restore-closed}.{receipt,log}
No live OBS profile, settings, session or plugin installs changed.
Actual desktop test requires a matching installed OBS Debian-family
x86_64 host; it is separate from CI libobs/Qt tests. Colorway-specific
visual review, hardware rendering and Windows/macOS remain unverified.
OBS 33.0.3 relocated SDK plus FFmpeg 8.1.3: all sixteen feature
subsets passed installed libobs and Qt widget matrix (not OBS 33 desktop).
Log /tmp/obs-starter-dock33.Cx539k/matrix.log.
Next: complete metadata schema and transactional generator hardening;
add shared native Windows/macOS qualification and safe installer policies.

## Transactional generator and build manifest

Added buildspec.schema.json (editor schema and shared feature registry),
required description metadata, optional generator --version, native CMake
preflight for required metadata, reserved CMake/Windows names, three-part
0..65535 versions, bundle ID, pinned dependency HTTPS URLs and SHA-256,
revision/debug-symbol maps and feature selection. Native validator runs
before project/compiler/dependency setup, and is reused by the generator
before publication; legacy workflow uses JSON parsing rather than grep.
Python generator additionally rejects duplicate JSON keys and supplied
Unicode control/format characters; CMake's JSON parser is not a strict
duplicate-key/Unicode validator. Existing derived repositories were not
migrated. Generation now requires CMake 3.28+ alongside Git/Python.

New projects are constructed in a private same-filesystem sibling, then
published using an OS no-replace rename (Linux renameat2, macOS renamex_np,
Windows rename). Refuses existing/dangling symlink destinations; unsupported
primitives fail closed. Trusted existing parent directory required; atomic
publication is not power-loss durability or a defense against a hostile
parent-directory replacement. Linux execution verified; Windows/macOS
implementation not runtime-qualified.

Regression tests before implementation reproduced unsafe metadata acceptance,
device names, dangling destination link and failed copy leaving partial output.
Final 10 generator tests, 3 manifest tests (23 malformed cases plus actual
pre-project configure rejection), recursive generated Git checkout tests passed.
Pinned OBS 32.2.0 shared qualification (before final additive workflow/docs and
pre-project test) passed 16/16 feature subsets, source privacy, base 3/3 native
CTest, staged actual module load and package inspection.
  /tmp/obs-starter-metadata32.NxKayg/qualification.log
  /tmp/obs-starter-metadata-recursive.pbsptr
Package SHA-256 e9dcfbe51a1d0d78bd2ad5c058f4d2ff995460c2b23b81d34f6e29eb0d7dbfb8.
No live install or hosted dispatch. General package deployment belongs in
obs-plugin-ci; reuse shared archive audit, payload hashes and upgrade verifier
instead of a second archive/installer engine in the starter.

Shared package deployment implemented in obs-plugin-ci 5062311, not
a separate starter installer or hosted pin change. Actual generated
all-feature OBS32 and OBS33 packages installed/upgraded/rolled back
in isolated /tmp/obs-managed-real.PuNTUJ; post-install audio and video
probes passed all three times, stale owned binary/resource removed,
user preset edited after upgrade preserved through rollback. Full
desktop dock test not part of that installer run. The initial exploratory
package command exposed caller shell-variable leakage from ci_stage
(global bin); made installed/base/bin local and verified the actual
OBS33 staging path plus caller variable preservation. No live install.

## Portable real-time runtime primitives

Added five opt-in C++17 headers under src/runtime:
SpscRing (fixed power-of-two exact usable capacity, partial/exact writes,
consumer-only discard; drop-new), RealtimeSnapshot (three pinned slots,
serialized publisher and concurrent readers; bounded drop/skip),
LatestMailbox (SPSC private write/read slots, atomic middle exchange,
overwrite pending not leased; preallocated CPU payload factory),
GenerationToken/RetryBudget/WorkerHealth (epoch equality, worker-owned
bounded recovery and monotonic observations), GraphicsScope/BlendScope/
FramebufferSrgbScope. Retained existing efficient scalar and packed atomic
settings; graphics guards now used by actual solid-source/video-dim.
No new scheduler, general MPMC/GPU frame pool, or mandatory dependency.
Sources inspected and lineage documented in PATTERN_SOURCES.md; no edits
to originating plugins. A generation check does not serialize a commit;
caller must tag/check at final consumer or serialize commit. Do not keep
references past visit, resize in flight, or use lossy snapshots for required
control delivery. All lanes must stop before destruction.

TDD: tests/runtime.cpp first failed to compile because headers absent.
Focused release test and real OBS audio callback fixture passed. Stress:
200,000 ordered SPSC elements, 50,000 concurrent snapshot attempts with
four readers, 100,000 mailbox publications with consumed+superseded
accounting. Deterministic pinned-slot contention and leased frame test,
generation, retry exhaustion/replenishment, health stale/error transitions.
Real libobs source capture -> owned stereo sample blocks -> separate
worker -> coherent telemetry/latest result, blocked consumer drops fifth
block, retired generation rejected, newest result checked, normal
callback removal and worker stop/join. Test-only source, not a production
feature. Real existing source/filter render pixel tests cover graphics
guard integration. Tests prove these exercised paths, not hard real-time
latency, formal lock-free correctness or broad GPU performance.

Linux CTest floor raised from 3 to 5; all feature matrix cases require
both runtime test markers. Pinned shared OBS 32.2.0 caller: 10 generator
tests, 3 buildspec tests, source privacy, all 16 feature subsets,
base 5/5 CTests, staged load/unload and package audit passed.
  /tmp/obs-starter-runtime32.fQBHxo/qualification.log
  SHA256 e9dcfbe51a1d0d78bd2ad5c058f4d2ff995460c2b23b81d34f6e29eb0d7dbfb8
OBS 33.0.3 relocated SDK + FFmpeg 8.1.3: all 16 installed feature subsets
passed (not full shared caller/desktop).
  /tmp/obs-starter-runtime33.eyJHgE/matrix.log
Clang 18 shared diagnostic runner on base starter with OBS 32.2.0:
ASan/UBSan 5/5 and separate TSan 5/5 passed, including new real audio
handoff; external SDK libs not instrumented. Not all-feature/Qt sanitizer
coverage. Logs/JUnit at /tmp/obs-starter-runtime-sanitizers.eERhtl.
Final additive documentation, skill structure and generator inheritance
checks passed (10/10 generator and 3/3 buildspec). No live installation,
hosted dispatch, push or Windows/macOS execution. Future: native
cross-platform shared CI adapters and optional worker/graphics primitives
as real consumers justify (GPU fences, explicit multi-consumer frame pool).

## Opt-in shared native adapters and compiler boundaries

Added .github/scripts/ci-native.py and native dispatch at the unchanged
shared engine pin 1ae02451126523bfd3b0775fde2a6e469aaf4777.
Workflow inputs retain default Linux; full profile can select Windows
x64, macOS arm64/x86_64 and exact OBS versions 32.2.0/33.0.3.
Native generated identity reads buildspec (no hardcoded starter name).
Explicit STARTER_EXTERNAL_SDK_VERSION uses exact config package paths,
checks exported targets and skips legacy Windows/macOS dependency
downloaders. Explicit Qt6 config for dock follows the pinned dependency
tree. STARTER_SHARED_PACKAGE suppresses legacy PDB/dSYM/pkg outputs;
legacy release workflows remain. Native stage validates exact installed
binary/resource inventory, license, bundle metadata and no symlinks;
maps Windows legacy installed layout to selected archive layout.
Engine owns actual build, native binary inspection and ad-hoc signing.
Native leg also compiles and requires runtime-primitives CTest with JUnit
verification; full native OBS/Qt runtime not enabled. Windows compiler
flags scoped to C/C++ and MSVC-only GL/LTCG, RC uses UTF-8 code page.
Native compiler flag behavior still unverified on actual Windows.

RED: initial native adapter tests fail missing hook. Final 5 fixture
tests pass (six layouts, invalid/missing/extra payload, configure options,
missing and disabled CTest rejection); generated native-dock child tests
passed before additive required-test checks. Actual Linux all-feature
explicit SDK32 configure/build 6/6 CTest; wrong version/missing path fail.
  /tmp/starter-external-sdk.6VWjym
Portable-only CMake build and exact hook/JUnit passed:
  /tmp/obs-starter-portable-ci.sELCBR/build
Full pinned Linux32 GCC qualification: 16/16 generated feature sets,
base 5/5 native CTests, staged load/package audit, metadata and privacy:
  /tmp/obs-starter-native32.1kUITU/qualification.log
Direct OBS33 Clang18 matrix: 16/16 feature sets and SDK identity rejection:
  /tmp/obs-starter-native33-clang.i3X78d/matrix.log
These matrix runs preceded additive portable-only option/JUnit gate;
that gate was subsequently independently exercised on actual local build.
Pinned planner accepts all six native rows. Both connected hosts Linux.
Native compilation, actual target CTest, signing and full host runtime are
unverified; no hosted dispatch or push. Actions permissions enabled but
budget eligibility not established. Shared engine hosted contract failure
46499513611 fixed separately in obs-plugin-ci 3ce2373 (canonical path
alias regression, local 6/6; no hosted retest). No caller pin change.

## Legacy dependency integrity

Fixed cached archive SHA-256 bypass and marker-based selection of unrelated
prefixes. Fresh downloads are TLS verified, bounded and hashed before
publication; existing suspect archives are preserved and fail closed.
Extraction is staged and validated before directory publication under a
cooperative dependency workspace lock; unowned/mismatched existing trees
are refused rather than deleted. Prebuilt/Qt version markers are checked
at the exact owned location and Qt config must exist. Corrected separate
CMake child arguments (Windows -A and scripting option; macOS architecture
list; no embedded shell quotes in prefix path). Existing marker format
retained. Extraction receipt is not a full content audit of mutable
extracted files/build trees; use shared exact SDK qualification where
available. Trusted single-writer workspace required; interrupted staging
may leave uniquely named scratch and a tree published before marker write
is deliberately not adopted. No native dependency downloads or host build
executed; pins unchanged.

RED /tmp/obs-dependency-red.log: actual script accepted corrupt cached
archive with valid old marker, skipped missing owned tree via external
prefix, deleted unowned destination. Final seven Linux fixture tests
passed: actual CMake ZIP extraction/reuse, invalid archive, preservation,
missing owned tree, wrong VERSION before publication, file:// download
hash/publish, child CMake argv recording for Windows and macOS. Generated
child passed initial six before additive argv test. Wired tests into both
shared caller paths. Legacy Windows/macOS builds remain unqualified.

Native-only planner correction: the pinned aggregate qualification
collector requires a Linux engine row even for a deliberate native-only
selection. Actual pinned planner reproduced rejection with constant true
collect flag. Conditional collector now enabled only when all targets
or Linux selected; each native leg still has its own archive gate.
Four selected matrix profiles passed the pinned planner (native-only 6,
full 8, Linux 2, mixed 4); all six adapter tests passed. No hosted run.

## Optional asynchronous audio-analysis archetype

Added audio-analysis as fifth composable feature. Production OBS audio
filter returns original buffer and copies bounded owned planar floats
(up to 8 planes, 4096 frames; 384 KiB raw triple buffer) using
AudioBlockAnalysis/LatestMailbox. Independent worker polls 5 ms with
interruptible shutdown wait; no allocation, lock, logging or worker wake
in steady-state audio callback. Worker computes aggregate finite-sample
linear RMS/sample peak, publishes RealtimeSnapshot, rejects stale
GenerationToken results at read. Enable signal and filter_remove retire
epoch. Callback copies, never retains OBS buffer; OBS serializes filter
audio callbacks under parent filter mutex in inspected 32.2 source.
Worker joined on destruction; strong source reference required for proc.
Native properties show on-demand refresh (not a live visual meter).
Versioned starter_audio_analysis_v1 proc outputs available, sequence,
frames/channels, age_ms, invalid_samples, rms/peak and independent
superseded/rejected lifetime counters. 500 ms capture age cutoff; disabled/
detached data invalidated, all-invalid unavailable. No LUFS/true peak,
spectral analysis, audio recording or guaranteed timing/CPU load.
No new Qt/model/network dependency; feature omitted from baseline
production code and absent from registration when not selected.

RED: missing feature source/core; first real attached-filter test failed
because OBS sets enabled after create (actual libobs source confirmed).
Fixed initial enabled default and subsequent host signal handling.
Portable runtime tests force supersession, finite RMS/peak, oversized/
empty block rejection, invalid samples, retired epochs and capture age.
Actual OBS source -> attached filter -> audio capture unchanged stereo,
first-use, proc fields, native property refresh, disabled/reattach, 128
block burst newest sequence, stale reading, remove and unload.
All 32 installed feature subsets passed on OBS32 GCC and OBS33 Clang:
 /tmp/obs-analysis-matrix32.eCjweL/qualification.log
 /tmp/obs-analysis-matrix33.SJNLzn/matrix.log
Full pinned Linux32 caller also passed 10 generator, 3 manifest, 7
dependency cache, 6 native adapter, source privacy, base 5/5 native
CTests and inspected archive. Package SHA256
a913e8dcf08effd042fc2bef746e39a7b34a2f2f830d7cec58a69d0073bde615
(changed locale resources even when feature unselected).

ASan/UBSan initially could not load C++ module from C-only probe
(undefined __ubsan_vptr_type_cache). Use C++ link driver for C media
probe. Subsequent feature test passed, LeakSanitizer reported allocations
on unnecessary OpenGL setup, including libdrm frames. Restricted graphics
initialization to video-selected tests; audio-only tests need no GPU.
ASan/UBSan+LSan 5/5, TSan 5/5 passed for actual audio-analysis module and
tests with Clang18/OBS32 after both harness fixes, no suppressions:
 /tmp/obs-analysis-sanitizers.uAH2aF/address-audio.log
 /tmp/obs-analysis-sanitizers.uAH2aF/thread-audio.log
External SDK not instrumented; not full Qt/video sanitizer coverage.
Both full 32-case matrices preceded final test harness fixes. Exact final
audio-only and all-feature configurations rebuilt and installed on both
SDKs, all native tests and staged-module probes passed (5/5,6/6 each):
 /tmp/obs-analysis-final.5ygVB6
Audio-only verified no OpenGL initialization. Final 10 generator and 3
manifest tests passed. No native Windows/macOS execution, real-time
deadline/CPU benchmark, live OBS install, push or pin change.

## Optional asynchronous video source archetype

Added async-video (sixth composable feature). Real native asynchronous
video input; one worker owns a reusable RGBA CPU vector and submits
complete frames via obs_source_output_video. Inspected OBS32 source:
host copies frame before return; no producer GPU calls or borrowed
input pointers. Bounds 16–1920 width, 16–1080 height, requested 1–60 FPS,
default 640x360@30. Three scanline pattern plus interior row copies,
animated stripe, explicit channel bytes. Maximum requested raw payload
7.91 MiB, not total vector allocation/OBS cache. Video-only unbuffered
OBS mode; do not transfer to A/V sync without deliberate timing policy.
Coherent config/show/enable revision under mutex; no mutex across OBS
calls. Worker alone flushes retired host cache before new revision,
interruptibly sleeps, skips missed pacing deadlines, joins on destroy.
One in-flight old submission may race control change before flush;
not an atomic renderer transition. No host call from worker before
first show. Allocation failure waits for changed control revision.
Proc starter_async_video_status_v1: running/idle/failed, submissions,
age_ms. Idle acknowledges cleared inactive revision; running indicates
current revision submitted, not proof of displayed pixels. Age is since
submission; -1 unavailable. Strong reference required for readers.

RED missing feature source; subsequent idle acknowledgement test failed
against first implementation, then passed with explicit cleared revision.
Real libobs frame leases verify actual RGBA bytes, stripe motion,
monotonic timestamps, resize/color, clamp, hide/disable/resume and
shutdown. Initial tests passed; retained-frame regression added after
full matrices, passed exact final single-source and all-feature builds
against both SDKs, installed all-feature probes and 6/6 CTests:
 /tmp/obs-async-green.vtnLNj/lease-ctest.log
 /tmp/obs-async-green.vtnLNj/lease-ctest33.log
 /tmp/obs-async-final.ygUcp7/{32,33}-{test,installed}.log
Additional actual 1920x1080 at configured 60 FPS retained old OBS frame
through 320x240 resize; old bytes/dimensions/timestamp intact:
 /tmp/obs-async-lease.CDWd35/probe.log
This is a max-size/ownership probe, not measured 60 FPS delivery.

All 64 generated installed feature combinations passed OBS32 GCC and
OBS33 Clang18 before additive retained-frame test and documentation;
production source unchanged. Shared pinned OBS32 also passed generator
10, manifest 3, dependency 7, native adapter 6, privacy, baseline 5/5
CTest, inspected ELF package SHA256
08b02d726aca605562f1132eea077779050aebaf948da0ed75888a00c844ff98.
 /tmp/obs-async-matrix32.Q7evVp/qualification.log
 /tmp/obs-async-matrix33.TapPkx/matrix.log
Final generator 10 and manifest 3 passed.

Graphics diagnostics: Clang18/OBS32 actual async source test functional
PASS under ASan/UBSan but LSan reports 3312 bytes / 7 allocations with
graphics/libdrm frames. TSan llvmpipe 4/5, mutex destruction race in
libgallium, with an independent existing solid-source test reproducing
the same failure class (LSan 3424 bytes / 9, TSan libgallium).
Alternate Mesa softpipe: actual async source TSan 5/5 without suppression;
LSan still 3312 bytes / 7; no clean full ASan/LSan claim. Neither SDK
nor external graphics libraries instrumented. Evidence:
 /tmp/obs-async-sanitizer.yh8yjX/{address,thread}.log
 /tmp/obs-async-graphics-control.00jB5N/{address,thread,softpipe-address,softpipe-thread}.log
No GPU hardware benchmark, guaranteed presentation rate, Windows/macOS
qualification, live OBS install, pin change or push.

## Optional exact-frame asynchronous video filter

Added async-video-filter, seventh composable feature. Native
OBS_SOURCE_ASYNC_VIDEO filter, 0–100% byte-domain desaturation for
full-range SDR RGBA/BGRA, alpha/padding preserved. Zero, unsupported
format/transfer, deinterlacing and invalid/oversized inputs bypass.
Two LatestMailbox triples plus one owned previous raw slot (7 x max
1920x1080 RGBA = 55.37 MiB reserved payload capacity per instance).
No borrowed OBS pointers cross callbacks; worker owns its mailbox
leases and never calls OBS. First supported frame copied/deferred via
release_frame(parent, frame) and null return. Next compatible callback
uses current host buffer for exact prior processed pixels or exact
prior original pixels when worker misses; original prior timestamp
and matching metadata, no newer-image timestamp spoof. Callback
does bounded copying, no worker mutex/wait/allocation. Worker polls
2 ms, interruptible join. Control revision packed atomically with
strength; detach and enable signals invalidate. Callback-local metadata
signature and timestamps/arrival-age reject discontinuities. Final
frame without successor not drained; invisible continuous-timestamp
cache flush can still emit one prior owned image. No AV sync or
throughput guarantee. Versioned starter_async_video_filter_v1 proc
reports queued/processed/fallback/bypassed/strength independent counters.

RED missing core header then missing selected feature source. Portable
tests force exact timestamp, alpha, stride padding, missed worker deadline,
old epoch, stale arrival and invalid input; 10,000-frame concurrent
producer/worker stress checks every returned prior timestamp and raw or
processed pixel, with periodic revision change. Actual attached filter
tests pass RGBA/BGRA, alpha, zero strength, unsupported BGRX, disable,
detach/reattach, timestamp-discontinuous same-format cache flush.
Actual async-video source -> async-video-filter passes. Normal OBS
output callback verifies rendered RGB 62 from input RGB 100/50/20.
Earlier test-thread manual render caused TSan lock-order inversion;
replaced with normal output callback. Clang18 deprecated ATOMIC_VAR_INIT
fixed via atomic_init. Final focused matrices 10/10 each OBS32 GCC
and OBS33 Clang18 including minimal, filter alone, each pair involving
filter, six preexisting features, all seven. Exact final logs:
 /tmp/obs-async-filter-qualified.WPH7jG/{32,33}.log
Default CI remains exhaustive 128 subsets, not rerun in full this turn.
Earlier shared pinned OBS32 focused run passed 10 generator, 3 manifest,
7 dependency, 6 native adapter, privacy, 10 focused combinations,
baseline 5/5 CTests, inspected archive SHA256
51e3496683f0b0ce442b5a413bf3e2b01927d4e865709585df9f6fed1d03e5d4.
 /tmp/obs-async-filter-focus32.GWnX9y/qualification.log
Shared run preceded additive concurrent/render tests; final focused
matrices tested those additions on both SDKs. Generator 10 and manifest
3 passed.

Diagnostics: native frame chain before added render regression passed
TSan softpipe 5/5; final runtime-primitives including concurrent frames
passes under TSan and ASan/UBSan. Full normal rendered-output TSan
4/5: lock-order inversion between gs_enter_context and
obs_source_get_frame entirely in libobs graphics thread; unfiltered
render control independently reproduces same lock-order cycle.
No TSan suppression, not a proof of deadlock occurrence. Final
ASan/UBSan functional render passes, LSan reports graphics allocations
similar to earlier control, full suite 4/5. External SDK not instrumented.
 /tmp/obs-async-filter-tsan.2fu7mc/{thread,address}.log
 /tmp/obs-async-filter-qualified-diag.vXOY7G/{thread,address}.log
 /tmp/obs-async-output-control.hyQHsw/thread.log
No real-time performance/AV sync, hardware GPU, Windows/macOS execution,
live install, push or engine pin change.

## Optional rendered-video GPU capture and CPU worker

Added gpu-capture as eighth composable feature. Native side-channel SDR
video filter, rate 0–10 samples/s (default 5), max 1920x1080. Sampling
draw captures immediate upstream using OBS skip-filter contract into
RGBA texrender, draws captured texture with premultiplied blend, stages
one surface. Non-sampling draws direct bypass. Unsupported geometry/
color space, rate zero and allocation failure bypass. Graphics-context
lane owns texture/surface/map/unmap/destruction; one outstanding stage,
map on later render at least 16 ms from stage, one attempt per draw.
Copy validated RGBA rows into independently owned triple mailbox before
unmapping. CPU worker polls 5 ms, computes channel byte means and
publishes coherent diagnostic snapshot. Three preallocated slots reserve
23.73 MiB maximum pixel capacity; nominal GPU target/stage payload
7.91 MiB each, actual allocations differ. Generation/age validation
(1.5 s), rate/enable/detach/resize/unsupported invalidation, conditional
epoch retirement avoids adopting racing control revision. Observable
allocation/begin/map failure backs off 1s. Proc starter_gpu_capture_v1
exposes availability, sequence, dimensions, age, RGBA means and separate
lifetime staged/mapped/failure/superseded/rate counters. No worker
graphics call or borrowed GPU pointer. Delayed stage is not a completion
fence: matching GL glMapBuffer and D3D11 Map READ flags 0 may block;
void stage API cannot independently certify transfer success.
No GPU zero-copy, inference or measured latency guarantee.

RED missing capture meter header/feature and missing conditional epoch
CAS. Portable tests verify stride, owned mapped-byte copy, supersession,
invalid input, retired generation, freshness and conditional retirement.
Native tests verify first stage without same-draw map, actual staged
pixel means and unchanged rendering, translucent alpha, dimensions,
disable/reattach, zero rate, oversized bypass. Actual native chains
solid-source, video-dim and async-video pass; normal OBS output
fixture explicitly selects BGRA (initial RGBA output label exposed
BGR channel order, separate RGBA staging readback was correct).
First full shared pinned Linux OBS32 and OBS33 direct focused matrices
11/11 each; all eight features, baseline, each pair with capture,
capture alone, seven previous features. Default 256 subsets exhaustive
not executed in full this turn. Shared baseline gate 10 generator,
3 manifest, 7 dependency, 6 native adapter, privacy, 5 CTests and
package inspection passed; SHA256
18cc5f8e2a1541d92ccfb2dcac6cb08df9ba30d5d776a6260fb6ae3514c5382d.
 /tmp/obs-gpu-capture-focus32.qgYwEi/qualification.log
 /tmp/obs-gpu-capture-focus33.dqjhi7/matrix.log

Initial TSan exposed libobs settings application/read race during rapid
fixture updates; test now queues settings merge on graphics lane,
waits for actual applied state, no production change or suppression.
Final capture-only TSan softpipe 5/5. ASan/UBSan functional tests pass,
LSan graphics shutdown 3424 bytes/9 allocations, same class/size as
earlier independent solid-source control; full address diagnostic 4/5.
External SDK/graphics libraries not instrumented.
 /tmp/obs-gpu-capture-diagnostic.etrCvD/{thread,address}.log
 /tmp/obs-gpu-capture-serialized.LVUSEZ/{thread,address}.log
Full focused matrices preceded final fixture-only settings serialization.
Exact final capture-only (5/5) and all-feature (6/6) CTests and installed
module probes pass on both SDKs, 22/22 CTests in four builds:
 /tmp/obs-gpu-capture-final.bxFCnf
Final generator 10/10 and manifest 3/3 pass; inherited GPU skill and
engineering guide updated. Actual Linux software OpenGL, not hardware
GPU performance, Windows/macOS runtime or nonblocking mapping.
No live OBS installation, publication or engine pin change.

## Optional Rust SIMD pixel kernels

Added optional STARTER_ENABLE_RUST_PIXELS=ON, off by default; explicitly
qualified native Linux x86_64 only. No crate dependencies, installed
rustup 1.93.1 via rustup run, baseline x86-64 PIC staticlib, panic=abort,
runtime AVX2 dispatch (OS support checked), scalar fallback. Only
gpu-capture and async-video-filter consume it; other modules do not
link the archive even in opt-in test builds. No OBS/Qt/graphics or
worker lifecycle moved into Rust. Three versioned C functions, C
header src/runtime/pixel-kernels.h, C++ wrappers/reference. Packed
owned disjoint CPU buffers, <=1920x1080 RGBA, numeric length/alignment/
overlap validation, caller owns allocation validity. No retained pointer,
allocator exchange or unwind; valid internal frames can use C++ fallback.
AVX2 channel sums with SAD and desaturation with exact 16-bit reciprocal
division, scalar tail, RGBA/BGRA alpha preserved. Full-strength shortcut.
First runtime dispatch warmed at module load; symbols hidden via
--exclude-libs and unused sections eliminated via --gc-sections.
Rust test and direct C ABI parity added to opt-in CTest, default
portable tests still C++.

RED missing Rust functions, then unresolved ABI before linking.
Cargo offline tests initially 2/2, later added exact reciprocal proof
for every 0..25550 value. Final Rust CTest exercises all 101 strengths,
both channel orders, unaligned input/output, vector tails, invalid
ranges, alpha, and C++ byte-exact parity through direct ABI including
full 1080p. Tests verify actual native output, capture and async filter
chain; optional archive linked only for consumer modules and symbols
not dynamically exported. CPack canary demonstrated Cargo target
leaked into source archive before targeted exclusion; final privacy
test passed preserving source and Cargo.lock. Generator 10/10 and
manifest 3/3. C++-only three-feature control with deliberately invalid
Rust compiler path 5/5 and no Rust archive/symbols.
 /tmp/obs-rust-cpp-control.aLQgXy/test.log
 /tmp/obs-rust-privacy-red.log

Measured actual linked AVX2 kernels vs C++ reference, Ryzen 7 7700,
identical generated pixels/outputs; median 5 x 100 calls, ms per 1080p
frame (C++ / Rust):
 GCC portable sums 1.2489 / .1841, gray63 7.6425 / .8691,
 gray100 7.7392 / .2370.
 GCC native sums 1.3224 / .1899, gray63 2.1871 / .9005,
 gray100 2.3054 / .2632.
 Clang18 portable sums 1.2949 / .1780, gray63 5.6737 / .8288,
 gray100 5.6087 / .2560.
 Clang18 native sums 1.3322 / .1752, gray63 1.1545 / .8403,
 gray100 1.1153 / .2329.
 /tmp/obs-rust-actual-bench.BSJE7c/results.log
Benchmark source tests/benchmark_pixels.cpp. Isolated kernel timing
not overall frame time, measured memory traffic or GPU performance.
Rust standard library size cost: same three-feature probe code/data/bss
~1,033,591 bytes before section GC vs 359,959 after, C++ ~48,655;
debug-stripped scratch file ~434 KiB vs ~67 KiB C++ (unstripped
Rust still ~3.8 MiB). No claim full stripped package size.

Rust-enabled focused matrices OBS32 GCC and OBS33 Clang 11/11 each
including baseline, each focus pair and all features; actual staged
module load and hidden symbols. Prior to final C ABI header,
rustup run and section GC. Exact final media (6/6) and all-feature
(7/7) CTests both SDKs, total 26/26, all four installed probes pass,
all AVX2 and local Rust ABI symbols, no dynamic ABI export.
 /tmp/obs-rust-final.ebDsrO/{32,33}-rust.log
 /tmp/obs-rust-gc-final.Ia7WqZ
Default exhaustive 256 subsets remains unchanged; not rerun in full.
No independent non-AVX2 host test, Rust sanitizer instrumentation,
ARM NEON, Windows/macOS integration, hosted Rust CI profile or
distribution license-notice qualification. No push or live install.

## Strided RGB resize and model tensor preprocessing

Added reusable caller-owned pixel-preprocess.hpp (C++ fallback) and
two versioned C ABI Rust kernels, starter_pixels_resize_rgb_v1 and
starter_pixels_tensor_v1, in src/rust/pixels/src/preprocess.rs. Strided
RGBA/BGRA -> canonical RGB24 or float32 CHW with per-channel scale/bias.
1..1920 x 1..1080, stride <=16384, active span lengths validated,
nonoverlap/alignment, coefficients finite magnitude <=1e6. Half-pixel
edge-clamped Q8 coordinates rounded to nearest 1/256; bilinear byte
rounded once then normalization. Alpha discarded, no unpremultiplication,
YUV/HDR, antialias, NHWC, or model-specific letterboxing implied.
No heap allocation in kernels, bounded stack coordinate table. AVX2
eight-pixel interpolation/gathers and exact 24-byte RGB stores, identity
fast path, direct CHW stores; scalar tails and fallback. C++ reference
validates identical contract without Rust. Both new Rust outputs and
existing gray output represent uninitialized destination storage via
MaybeUninit, not a slice of initialized elements. No arbitrary pointer
provenance guarantee; caller owns accessible initialized input span.
No production tensor generation without a consuming model.

RED missing Rust functions/Norm. Final 8/8 offline Rust release tests,
including scalar vs AVX2 vs separate RGB/normalization, shapes and
orders, unaligned/padded rows, invalid input/no writes, uninitialized
destinations. C++ portable tests verify known 2x2 -> 1x1 and exact
Rust/C++ parity for varied shapes including 1080p source, padding and
trailing canaries. Native GPU capture test copies actual staged RGBA
bytes, unmaps and exits graphics, then independent joined CPU worker
converts to 9x7 CHW and verifies all three planes. Test-only bridge
not a production inference integration. New preprocess.rs tracked
as dependency of both rustc invocations; generator copies source.
Final Rust-enabled focused matrices OBS32 GCC and OBS33 Clang18
11/11 each, native installed module probes, actual worker readback,
baseline, each capture pair and all eight features:
 /tmp/obs-preprocess-qualified.vrJ89h/{32,33}-rust.log
All-feature C++ controls both SDKs 6/6 each, installed probes,
invalid rustup path ignored, no archive/symbols. Generator 10/10,
manifest 3/3, actual CPack source privacy passed:
 /tmp/obs-preprocess-cpp-final.1a0NGt
Default exhaustive 256 subsets not rerun in full.

Benchmark tests/benchmark_preprocess.cpp, Ryzen 7 7700, Clang18
-march=native -ffp-contract=off, median five batches (100 calls for
smaller sizes, 30 calls for 1080p), exact parity. First fused AVX2
version with scalar RGB output, C++ separate/Rust fused (ms):
224x224 .2812/.0948, 640x360 1.3583/.3820,
1920x1080 3.4935/.8732.
 /tmp/obs-preprocess-bench.MlQOtn/results.log
Final shared interpolation and AVX2 RGB packing, Clang:
out shape        C++ separate / Rust RGB+C++ norm / Rust fused
224x224          .2851 / .1202 / .1116
640x360          1.3731 / .4027 / .3778
1920x1080        3.6834 / 1.8897 / 1.3686
RGB-only resize C++ / Rust .2791/.0981, 1.3008/.3700,
2.4961/.2608 respectively. GCC results same file:
 /tmp/obs-preprocess-simd-bench.vNfHTx/results.log
Latest full-size fused benchmark slower than initial implementation;
both still faster than tested separate C++ path, timing variability
and refactor tradeoff not independently isolated. Kernel benchmarks
exclude OBS capture/upload and model inference. Final Rust crate
no external deps; no Rust sanitizer instrumentation, non-AVX2 hardware,
NEON, Windows/macOS or actual model tensor compatibility qualification.
No live install, migration of other plugins or push.

## Rendered GPU worker round trip

Added optional ninth feature gpu-worker-filter, native SDR rendered
source -> reusable RGBA capture target -> later stage map -> owned
CPU input mailbox -> worker desaturation -> owned output mailbox ->
graphics-lane dynamic RGBA texture map/upload -> actual OBS draw.
Optional Rust AVX2 or dependency-free C++ kernel. 0–10 samples/s,
default 5, zero bypass. 1920x1080 limit, premultiplied byte alpha
preserved. One stage pending, at least 16 ms to map, 5 ms worker
polling. Two preallocated mailbox triples (47.46 MiB maximum CPU
pixel capacity), no steady-state CPU allocation. Graphics texture
reused across compatible frames. Shared rendered-rgba.hpp captures,
draws and uploads in existing graphics context; gpu-capture uses
same capture/draw helpers. Worker never calls OBS or graphics.
Epoch, geometry and capture-age validation before upload and draw;
350 ms age limit from stage invocation; live upstream fallback.
Observed target/size/control/enable/detach/unsupported transitions
retire result; one-second retry backoff on observable graphics
failure. Generation check cannot retract a racing submitted draw.
Status starter_gpu_worker_v1 distinguishes fresh draw submission,
staged/map/complete/upload/allocation/draw/failure counters.
Latest-result policy repeats processed frame and can alternate live
fallback at low rate, not exact-frame or A/V synchronization.
Map/unmap may block or lack completion confirmation; no zero-copy
or GPU performance claim. No actual model integration.

RED: portable processor header missing, then selected feature source
missing. Portable tests forced invalid geometry/stride, unread input
and output supersession, stale and retired result rejection, and
invalidation during consume visitor. Native tests actual first live
draw, delayed readback, gray upload and reuse, expiry without draws,
disable/re-enable, attached resize, translucent alpha, detach/
reattach, rate zero/resume, oversized passthrough. Native program
output matches gray pixels from fixture and animated async-video
source, not just CPU bytes. Existing capture regression also passes
after shared graphics helper extraction.
 /tmp/obs-gpu-worker-chain.CxA1Xs/test.log
Rust-enabled focused matrix 12/12 each actual OBS32 GCC and OBS33
Clang, including baseline, new feature alone, every pair with new
feature, old full set, and all nine features; actual installed probe,
Qt isolation, hidden Rust symbols:
 /tmp/obs-gpu-worker-matrix.B6Rp4a/{32,33}.log
C++ all-feature 6/6 CTests each SDK and installed probes, deliberately
invalid rustup ignored, no Rust archive or symbols. Generator 10/10,
buildspec 3/3, CPack source privacy 1/1:
 /tmp/obs-gpu-worker-cpp.YGQCTm
Default exhaustive matrix now 512 combinations; focused slice run
rather than entire power set. No new sanitizer qualification,
hardware GPU, Windows/macOS, inference or A/V timing measurement.
No live install or push.

## Native local ONNX edge model integration

Optional STARTER_ENABLE_ONNX_EDGE, off by default, native Linux with
gpu-worker-filter and explicitly supplied API17 header. Runtime resolved
through C API and STARTER_ONNX_RUNTIME trusted absolute path, no hard
ORT ELF dependency, no runtime code path in scene settings. No bundled
model or runtime, no downloads. Worker owns load/run/release and model
revision; changes retire prior frame epoch. Explicit empty model path
selects demo; selected model loading/failure live bypass, no silent
CPU/demo/cloud retry. CPU two intra-op threads or explicit required CUDA
provider (CPU partitions possible); provider inventory checked before
CUDA API call. Partial failed processor output has invalid tag.
Model state/run/error proc fields. In-progress ORT call can delay worker
join; no hard cancellation, model memory cap or universal coexistence claim.

Reused Neural Field Notes 9e9bc87 fixed PiDiNet export
public/models/pidinet-160x96.onnx, sha256
01a6095bbf02fa3bf3d71dceea3a7f0793ef870c755dc6212e49b7b9095844ed.
One float32 image [1,3,H,W] -> edges [1,1,H,W], fixed multiples of
8, H<=384 W<=640. Existing src/pixels.ts confirms BGR CHW /255.
Q8 bilinear byte-domain resize, stretch; finite clamped edge output,
nearest upsample and premultiply by original alpha. Not generic
ONNX or matte. Rust preprocessing optional, no model-specific cloud.
No production changes to other repos.

RED missing onnx-edge.hpp; real standalone CPU model transformed
15344/15360 pixels, gray range 0..251, exact repeated output.
Actual program output matches separately executed model (16x16
fixture, RGB tolerance 2); invalid path returns live input, valid
reload matches new output, empty model returns demo. Portable
processor failure rejects partially written bytes. CPU runtime
1.17.1, CUDA runtime 1.23.2 (existing Sound cache), CUDA12.9,
cuDNN9 existing ComfyUI libraries, RTX2070 SUPER. Profiling recorded
1608 CUDAExecutionProvider kernel events, no other provider event
in profiled run, not a general no-CPU-partition guarantee.
Initial warm mean 13.897ms CPU / 2.597ms CUDA (10 calls including
pre/postprocessing, excludes OBS staging/presentation). Final
32 CPU 13.358ms, 33 CPU 14.196ms, 32 CUDA 2.377ms,
33 CUDA 2.334ms. Isolated measurements not end-to-end FPS.
 /tmp/obs-onnx-qualified.84TheJ/cuda-profile_2026-11-30_21-53-58.json
Intermittent CUDA crash on second installed-module run, reproduced
on repeated unpinned test; gdb run passed, no definitive stack
root cause. RTLD_NODELETE keeps library mapping process lifetime;
session/env/tensors release normally. Ten consecutive pinned
installed tests passed. Initial explicit CUDA call on CPU-only
runtime also segfaulted; inventory preflight fixed, clean exit 1
with Required CUDA execution provider unavailable; automated
regression in actual CPU model test. No suppression.
 /tmp/obs-onnx-qualified.84TheJ/cuda-repro-2.log
 /tmp/obs-onnx-qualified.84TheJ/cuda-pin-{1..10}.log
 /tmp/obs-onnx-qualified.84TheJ/no-cuda-fixed.log
Exact final Rust-enabled three-feature builds OBS32 GCC and OBS33
Clang, CPU and CUDA each: 7/7 CTests per build (28/28), four
installed module probes, no hard ORT dependency; actual reload.
 /tmp/obs-onnx-qualified.84TheJ/{32-cpu,33-cpu,32-cuda,33-cuda}-verified-test.log
ONNX enabled without Rust 6/6, incompatible actual AnimeGAN rejected.
 /tmp/obs-onnx-cpp.ITrZAd/test.log
Default all-nine feature C++ no-ONNX 6/6, no ORT dependency or ONNX
test binary, source-package privacy pass; generator 10/10 and
manifest 3/3 final. Default 512-combination matrix not rerun.
 /tmp/obs-onnx-default-control.URZqiD/test.log
OBS graphics tests use llvmpipe; inference CUDA uses actual hardware.
No live OBS install, push, Windows/macOS, sanitizer or A/V
synchronization qualification. Runtime and model compatibility
beyond tested local files is unverified.

## Persistent CUDA I/O binding and physical OpenGL texture interop

Optional binding checkbox in existing ONNX edge worker, requires
explicit CUDA, default off. ORT C API device-0 Cuda allocator creates
persistent float input/output tensors, validates actual device memory
info, binds both, retains pointers for session lifetime. CUDA driver
ABI dynamically resolved libcuda.so.1 with scoped primary context,
no hard CUDA/ORT ELF dependencies or CUDA toolkit needed by module.
CPU-mediated production path uploads normalized host tensor and
downloads edge tensor into reusable buffer; no claim eliminated
frame transfers. run_device/device_input/device_output allow trusted
device producer/consumer, one serialized worker, caller owns
synchronization and lease lifetime. No silent fallback if binding fails.
model_bound proc reports initialized binding.

RED missing binding constructor/device_bound; actual changing-frame
comparison vs original CUDA Run with alpha, 5 rounds within one byte.
Production native tests exercise binding selected, actual model output,
invalid model bypass, valid reload, explicit demo recovery.
Exact all-nine-feature builds:
 OBS32 GCC CUDA+Rust binding 8/8, OBS33 Clang CUDA+Rust binding 8/8,
 both installed module probes; OBS32 CPU no Rust 7/7, OBS33 default
 no ORT/Rust 6/6. No direct ORT/CUDA DT_NEEDED. Generator 10/10,
 manifest 3/3, CPack privacy 1/1. Default exhaustive 512 not rerun.
 /tmp/obs-binding-final.EEtvHX/{32-bound,33-bound,32-cpu,33-default}-test.log

Experimental reusable cuda-gl-edge.cuh separately compiled by nvcc
12.9 sm_75; actual OBS native OpenGL on NVIDIA RTX2070 SUPER,
driver 615.71.09, ORT 1.23.2, CUDA12.9/cuDNN9, previous PiDiNet
160x96 model unchanged. GL resource registration/map/unmap on
graphics lane, checked device 0, RGBA8 2D/extent/geometry/distinct
resources, worker-only CUDA surface read Q8 BGR normalization
into bound device input, RunWithBinding, GPU postprocess into mapped
output, four-byte invalid status transfer. Worker session persists;
graphics context released during model processing. Map/unmap and
synchronization may block. Test waits outside context; not a
production scheduler or installed interop filter. Fatal GPU/unmap
errors require quarantine; no production fault recovery claim.
No host frame/tensor bytes in this bridge (verification uses separate
host reference/readback); no GPU zero-copy-internal/fence claim.
Actual drawn OBS result 7 changing frames per size 127x73,160x96,
1920x1080, both SDKs, all 42 byte-exact including alpha. Reject
aliased mapping before CUDA call. Software llvmpipe negative clean
exit 1 invalid device context. Initial proof synchronous inside
graphics scope, refactored to persistent independent worker.

Final benchmark: warm median of 6 after first frame per size,
serialized stage/map/copy + C++ host pre/postprocess + CUDA Run +
dynamic upload submission vs direct map/worker inference/unmap.
Excludes source capture, validation draw/readback, allocation setup;
not actual live-filter FPS nor Rust baseline.
                 OBS32 host/direct ms     OBS33 host/direct ms
127x73           2.067 / 2.015            2.301 / 3.200
160x96           2.527 / 3.513            2.091 / 3.765
1920x1080       11.472 / 4.626           11.186 / 4.547
Small frames mixed/slower; full HD ~2.46–2.48x in this probe.
 /tmp/obs-cuda-gl-qualification.4uaXA3/test.log
 /tmp/obs-cuda-gl-qualification.yGdVg1/test.log
 /tmp/obs-cuda-gl-qualification.4uaXA3/software-negative.log

Next: non-waiting production scheduler with independent capture/work/
display textures, generation-tagged mapped resource leases, poll
completion, defer resize/detach destruction, and actual filter output
on hardware. No live OBS install, push, hardware production filter,
cross-platform interop, GPU failure injection, sanitizer qualification,
other model/provider or A/V sync claim. No downloads.

## Direct CUDA/OpenGL filter scheduler

Completed optional STARTER_ENABLE_CUDA_GL_EDGE (default OFF, requires
native Linux ONNX edge mode + gpu-worker-filter + local CUDA toolkit).
Registers <module>.cuda-gl-edge separately; no change to default
archetypes. nvcc builds one PIC translation unit with explicit target
architecture and no FMA contraction; optional shared libcudart.so.12
dependency only in direct-enabled module. No hard ORT dependency.
Trusted process runtime path and local PiDiNet model; explicit CUDA
bound session, no CPU/host-mediated substitution.

Graphics context owns one capture texrender and two registered output
textures (up to 23.73 MiB RGBA8 capacity excluding driver/ORT storage).
One mapping lease at a time; release/acquire job states, persistent
worker never calls graphics, polls completion without waiting on
inference in render. Output is unmapped before promotion; independent
display texture can be drawn while work is mapped. Capture rate 0–10/s,
350 ms freshness. Resize/target/enable/detach/rate/model generation
changes retire work; render/tick reclaim stale completion, destruction
joins worker before unmap/unregister/delete. No unbounded frame queue.
Missing/failed model, unsupported space/geometry or stale result
bypasses live input. Poisoned map/unmap/unregister resources quarantined
rather than reused (bounded resource retention per instance until
process exit); no injected fatal driver failure qualification.
Map/unmap, allocation, graphics context acquisition, CUDA sync and
worker shutdown can still block; no hard latency/cancellation or
zero-copy internal/provider-wide guarantee. Proc starter_cuda_gl_edge_v1
reports available/busy/state, submitted/completed/presented/retired/
failures, sequence and geometry. Empty model and zero rate bypass.

RED: selected .cu missing; first build caught noexcept tag constructor
requirement. Native positive program-output test initially found fixture
resize default color and deferred reload polling defects, fixed.
Physical RTX2070 SUPER NVIDIA OpenGL 615.71.09 CUDA12.9/cuDNN9 and ORT
1.23.2, same trained 160x96 PiDiNet. Final all-nine-feature opt-in
Rust + binding + direct filter builds OBS32 GCC and OBS33 Clang,
8/8 CTests each and installed module probes pass. Normal OBS program
pixels match independently run model, disable live passthrough,
outstanding mapped lease retired on detach/readd, resize accepted
only at new geometry, invalid-model error live bypass and real reload.
32 default all-nine C++ without ONNX/Rust/CUDA 6/6, direct type
absent, no CUDA/ORT DT_NEEDED; direct type present in opt-in tests.
Generator 10/10, manifest 3/3, source archive privacy 1/1.
Evidence /tmp/obs-direct-final.hTkdJn/{32-direct,33-direct,32-default}-test.log
and {32-direct,33-direct}-installed.log. Isolated generated baseline
excluded concurrent unstaged asset-worker change from another session;
did not edit/stage its work. Prior 42-frame byte-exact physical GPU
probe and software GL rejection remain separate qualification.
No sustained FPS, hard RT deadline, Windows/macOS, multi-device,
arbitrary models, A/V sync, full 512-combination or new sanitizer claim.
README now leads with maintained starter and direct-filter instructions;
engineering guide updated to actual scheduler contract. No live install.

## Hosted push qualification and formatting follow-up

GitHub Actions run 46576696110: Windows, macOS and Ubuntu default
legacy build/package/upload jobs passed; only clang-format and gersemi
failed. This is hosted build/package evidence, not native Windows/macOS
runtime qualification or a shared-engine matrix pass. Reproduced both
formatting failures locally with the exact CI versions (clang-format
19.1.1, gersemi 0.21.0). Applied formatting to affected C/C++ and
CMake files, including the already committed asset-worker additions.
Both original CI wrappers now pass for the full changed-file set
since 953e8d5. Generator 10/10, manifest 3/3, CPack privacy 1/1,
OBS32 generated all-feature default 6/6 and physical CUDA+Rust direct
8/8 passed, including the asset-worker regression. Evidence:
 /tmp/obs-format-ci.YbreZh/{clang-red,gersemi-red,default-test,direct-test}.log
For future pushes, run the actual formatter wrappers with CI's
versions against changed files before committing. Do not substitute
clang-format 18 or disable the checks. Hosted rerun still needs
verification.

## Published shared CI migration

Shared engine d6f3a2eac8057c805358daf2ec08b40be918f435 published,
all four hosted contract jobs green (run 46581295792), 94 local
Python contracts and pinned Rust checks passed. Exact local engine
OBS32 focused default packaging pilot 12/12, base CTests 5/5,
installed module probe and observed build receipt SHA256
8594c90bfcb656dae63e08fa1296666dd62d12a49613d2d651ef3b728f99e94a.
 /tmp/obs-ci-published-pilot.rsVw71/qualification.log
Starter's previous legacy push run 46578207089 also passed all
three platform builds and both format checks; not shared SDK matrix.

Advanced both shared workflow/engine pins to d6f3a2e. Replaced
starter formatting wrapper jobs with shared format.yml, including
CUDA source; actual 43 C-family/CUDA and 25 CMake files passed
with exact pinned tools. Legacy build/release path unchanged.
Hosted dispatch now explicitly selects linux-feature-focus
(default gpu-worker-filter, 12 configurations; all = 512) and
linux-rust-pixels (default false; opt-in pinned Rust 1.93.1).
Local no-focus remains exhaustive. Caller owns dependency policy;
no mandatory GPU/ONNX/Rust changes to shared build engine.
Four dispatch/profile tests passed, generator 10/10, native adapter
6/6. Initial actual Rust shared packaging pilot failed because
shared test HOME isolation hid installed toolchain. Regression
test RED missing preservation; caller now explicitly exports
resolved RUSTUP_HOME only for selected Rust profile before shared
driver replaces HOME. Default no Rust path unchanged.
 /tmp/obs-ci-new-pin-rust.zhWPOi/qualification.log
 /tmp/obs-rust-home-red.log
Final full focused Rust caller pilot OBS32 12/12 generated
configurations with actual staged module loads, 5/5 base CTests,
archive SHA256 ce41ed58802b19faa6cd0cf2f59935fa319f8e57d5f7a65e3abf69f11dea935f
matches C++ pilot exactly. No claim 512 subsets, hosted starter
matrix or hardware inference qualified by this run.
 /tmp/obs-ci-rust-home-fixed.0YYP8Z/qualification.log
Other 15 shared CI callers retain their existing pins.

## Second architectural audit: bounded default feature qualification

Audit supplied 2026-11-30 (100-item follow-up). Reconciled hosted
OBS32 Rust qualification run 46582604284: all four jobs passed
(plan, engine, build, collector). Shared CI engine remains d6f3a2e.
Implemented audit #88 and automatic Linux regression gate (#79):
deterministic pairwise default, empty/full, every singleton and
every all-but-one composition. All four binary states for every
feature pair proven by anchors; not exhaustive higher-order or
all isolated pair pipelines. Nine features = 20 builds versus 512.
Explicit feature focus remains available; "all" opts into exhaustive.
Automatic PR and main/master push shared OBS32 qualification,
no release or changes to existing legacy platform build. Manual
dispatch still supports both SDKs and opt-in Rust.
RED missing planner; pair coverage tests verify 0,1,2,9,16,40
features, deterministic uniqueness and anchors, focus/exhaustive.
2 planner tests, 4 profile tests (including push/PR), 10 generator,
6 native adapter (including one-leg linux-obs32 planner) passed.
Actual pinned shared OBS32 C++ caller: all 20 generated builds,
CTest and installed-module probes, missing effect fallback, direct
Qt dependency isolation, base 5/5, staged archive inspection pass.
Evidence /tmp/obs-pairwise-sdk32.qSj19Q/qualification.log
(200.63s total; archive SHA unchanged ce41ed58802b19faa6cd0cf2f59935fa319f8e57d5f7a65e3abf69f11dea935f).
No hosted execution of this new automatic gate, no full exhaustive
or new OBS33/Windows/macOS runtime qualification claim. Remaining
audit priorities: native headless module/audio qualification, safe
worker wakeup and geometry-sized storage, reduced-resolution GPU
readback and edge-plane presentation (preserve exact measurement/
frame semantics), private CUDA stream, YUV, explicit ModelSpec,
then measured no_std Rust footprint. Audit estimates are hypotheses,
not measured gains. No other repo or live OBS changes.

## Native headless runtime gate (audit #89)

Added STARTER_ENABLE_HEADLESS_TESTS independent of full Linux media
qualification. Shared native adapter enables it, requires exact
four CTests (runtime-primitives, logging-format, runtime-obs-audio,
module-load) through JUnit, and rejects absent/disabled/failing
cases. Native SDK/dependency loader paths explicit, isolated
profile environment. Tests open the actual privately staged module
and resources; selected/unselected source registration and locale
metadata verified, real audio capture -> owned queue -> worker
handoff, shutdown. macOS candidate bundle ad-hoc signed before
test; no public stage until gate passes. Existing Linux full video
tests retained. No new shared engine or other caller changes.
RED missing native headless configuration/gate; 7 adapter tests
passed with real CTest fixture negatives and private-stage cleanup.
Actual generated OBS32 headless-only build with selected audio gain,
audio analysis, GPU worker and native dock: 4/4, installed module
loaded, missing staged module rejected (obs_open_module -2).
 /tmp/obs-native-headless.jKqO94/{test,negative}.log
Full all-nine feature Linux builds OBS32 GCC and OBS33 Clang
6/6 CTests each, registration and audio checks pass. Generator
10/10, manifest 3/3 and shared pinned format check 68/68.
 /tmp/obs-headless-full.wyLz2k/{32,33}-test.log
No Windows/macOS runtime evidence until actual hosted tests complete;
graphics and desktop frontend qualification remain distinct.

## Worker notification and adaptive audio polling (audit #16, partial #20)

Four video/control workers (async-video-filter, gpu-capture,
gpu-worker-filter, direct CUDA GL) now use WorkerWake, a C++17
libobs semaphore wrapper with one coalesced pending token and
stop-before-join. Publish before notify, acquire token then clear
pending before consuming. No periodic idle polling, no application
mutex on producer notify; OS semaphore post is not hard-RT-safe.
Model revision changes wake workers; direct CUDA rate read once.
Audio callback remains allocation/lock/notification-free: worker
polls 5ms active, backs off to 50ms disabled or after ~100ms idle;
enable/control and stop interrupt wait. First block after idle can
wait longer; no measured microsecond latency guarantee. Async-video
source retains its deadline pacing. No claim of resolving all CUDA
state races or device-global synchronization.

RED missing worker-wake.hpp; real SDK wake test coalesces before
wait, observes one idle wake over 50ms, delivers latest of 20,000
concurrent publications, and joins on stop. Full all-nine OBS32 GCC
and OBS33 Clang default 6/6 each. Physical NVIDIA CUDA+Rust+direct
all-nine builds OBS32 and OBS33 8/8 each; normal program pixels,
invalid-model bypass/reload, mapped lease retirement, resize and
installed probes all pass. Evidence
/tmp/obs-worker-wake.ga15pq/{32,33}-wake-test.log
/tmp/obs-worker-wake.ga15pq/{32,33}-cuda-{test,installed}.log
Generator runtime inheritance assertions derive from actual tracked
file set (audit #67), 10/10 generator, 3/3 manifest, 7/7 native
adapter, exact pinned formatting pass. README and inherited skill
updated. Native shared CI run 46588400287 stopped in fixture path
comparison before SDK build on all three non-Linux hosts; canonical
path correction f404b0d pushed; rerun 46589009116 dispatched. No
new hosted runtime claim or performance measurement; no live install.

## Geometry-fitted CPU video storage

Native OBS32 rerun 46589009116 passed on Windows x64 and both macOS
architectures at f404b0d: actual headless logging, module load, audio
and portable tests plus native package inspection/signing. Not full
graphics/frontend tests; later worker/storage changes not covered
by that run.

Implemented bounded lazy FrameStorage for CapturedFrameMeter,
RenderedFrameProcessor and AsyncFrameProcessor; default 1080p cap
unchanged. Each slot allocates exact active tightly packed bytes
only on first use or byte-size change, on its owner lane. Release
old private allocation before new allocation; retained older
pending/leased slots shrink only when recycled. LatestMailbox
try_publish rejects failed fills without exchanging ownership or
superseding pending input. Failed output allocation publishes
invalid metadata; async exact-frame raw fallback retained. Invalid
stride arithmetic rejected. Allocation can stall a video callback
on first use/resize; no hard RT claim, audio storage unchanged.
No 4K, GPU storage reduction or process RSS claim.

RED missing storage accounting and allocator policy. GREEN actual
allocated requested payload (meter/rendered/async), after eight
sequential offer/process/consume cycles per geometry:
640x360 2764800/5529600/6451200 bytes (88.89% below 1080p cap);
1920x1080 24883200/49766400/58060800 bytes;
320x180 691200/1382400/1612800 bytes (97.22% below cap).
Zero initial frame pixel payload. Deterministic allocation-failure
injection proves rejected input preserves pending, invalid output
not accepted, exact raw fallback and recovery. Blocked worker
lease survives 63 producer geometry changes; retired result
rejected and newest frame accepted. Full portable runtime
ASan+UBSan+LSan and TSan passed on Linux, no suppressions.
All-nine feature generated OBS32 GCC and OBS33 Clang default 6/6
each; physical NVIDIA CUDA+ONNX+Rust/direct 8/8 each; installed
module probes 2/2. Generator 10/10, metadata 3/3, matrix planner
2/2, profile 4/4, adapter 7/7; pinned formatter 70/70.
Evidence /tmp/obs-geometry.IbtW74/{runtime,address,thread,32-test,33-test,32-cuda-test,33-cuda-test,32-cuda-installed,33-cuda-installed}.log.
README and inherited worker guidance updated. No live install
or other plugin changes. Next: explicit reduced-size GPU staging
for model paths (preserve exact meter semantics), then edge-plane
presentation and private CUDA stream; benchmark rather than
assume transfer-volume gains equal latency gains.

## Model-resolution GPU staging and measured transfer reduction

Native OBS33 run 46657913492 at 9a6727f passed Windows x64 and
macOS ARM64/x86_64 headless runtime and packaging, in addition
to prior OBS32 native qualification. Not full desktop/graphics
tests and not evidence for later changes.

Optional "reduced" setting in ONNX GPU worker filter, default
false, only when validated model ready and neither model
dimension exceeds source geometry. Capture upstream once at full
resolution, render byte-domain linear clamp sample into independent
model-sized RGBA8 texrender; restore blend/sRGB/matrix state.
Stage/map/copy only sampled RGBA, process on worker, upload
sample-sized RGBA, scale with native OBS draw. No extra render
of upstream on reduction failure (live captured texture drawn).
Tag source and sample geometry separately, retire on config/size
change, validate both at upload/draw. Status width/height retain
source meaning, sample_width/sample_height report actual sampled
result. Exact meter, demo, default full-resolution model and direct
CUDA GL untouched. Approximate input Q8 rounding, interpolated
output, and sampled rather than original full-resolution alpha.
No 4K extension, area filter, zero-copy, hard latency or exact
matte claim.

RED missing reduce_sdr_rgba; first integrated CPU test caught
incorrect stage admission dimensions (rejected frame); fixed.
Real patterned 18x14 -> 9x7 RGBA sampling (including alpha,
1-byte tolerance and restored sRGB state); actual normal program
pixels for 320x192 -> 160x96 match independent PiDiNet and linear
presentation reference. Full-size switch restore and smaller
source exact-mode recovery passed. Runtime tests reject invalid
source/sample geometry and preserve geometry metadata.
Final all-nine generated builds: OBS32 CPU 7/7, OBS32 physical
CUDA+Rust/direct 8/8, OBS33 physical CUDA+Rust/direct 8/8, OBS33
default 6/6, both CUDA installed probes pass. Generator 10/10,
metadata 3/3, exact shared format 71/71. Evidence:
 /tmp/obs-reduced-qualified.xyWfey/{32-cpu,32-cuda,33-cuda,33-default}-final-test.log
 /tmp/obs-reduced-qualified.xyWfey/{32-cuda,33-cuda}-final-installed.log
Original full/native lifecycle regressions retained. No new
sanitizer, cross-platform graphics or hosted-current-revision claim.

New reproducible tests/benchmark-reduced-staging.sh and .cpp:
physical NVIDIA RTX2070 SUPER OpenGL 615.71.09, Ryzen7700,
OBS32.2.0, CUDA12.9/ORT1.23.2, bound CUDA model PiDiNet160x96;
same C++ model and helpers, alternating full/reduced cycles,
median 10 warm cycles. Serialized reduce (if selected) + stage/
map/copy + CPU prep/post and bound CUDA model + upload admission,
excluding source capture, final draw, real worker scheduling and
upload completion. 640x360 3.274 -> 2.320ms (1.41x);
1920x1080 10.896 -> 3.235ms (3.37x). Packed RGBA readback+upload
16,588,800 -> 122,880 bytes at 1080p (135x less, 99.26%).
Six CPU slot payload at model resolution 0.3516MiB vs 47.46MiB
at full HD after warmup (derived from actual storage contract).
 /tmp/obs-reduced-benchmark.hCU0A4/test.log
Bench is not a Rust baseline, sustained FPS or cross-backend
claim. Docs and inherited GPU skill updated; next compact
edge-plane upload with explicit alpha policy and/or private
CUDA stream. No live install or other plugin changes.

## Dedicated CUDA compute and interop streams

Bound ONNX CUDA sessions now own a nonblocking stream in device 0
primary context. ORT API 17 V2 user_compute_stream pointer set and
checked before session creation. Normal provider Run synchronization
retained; explicit stream synchronization before/after bound Run.
Stream lifetime extends beyond all ORT objects. CPU-mediated tensor
uploads/downloads use stream-ordered driver async copies with lazy
reusable pinned host buffers (245760 bytes for PiDiNet160x96), no
host tensor allocation on direct mapped path. Direct filter graphics
resource set owns separate persistent nonblocking interop stream;
map/unmap use that stream. Worker synchronizes map handoff, runs
prepare/inference/finish and pinned four-byte status copy on private
compute stream, completes before publication. No explicit device/
context-wide sync in production paths. Driver and provider internals,
map/unmap, allocation and teardown can still stall. On uncertain
compute completion, poison instance and quarantine mapped arrays,
surfaces, streams, session and flag; worker exits, graphics bypasses,
no unmap/reuse. Actual fatal-device failure not injected.

RED missing compute_stream and host_transfer_bytes interfaces.
Actual RTX2070 SUPER CUDA12.9 / ORT1.23.2 probe: both warmed
host-mediated transfers/inference and mapped inference completed
while unrelated nonblocking stream deliberately pending; 21
patterned frames across 127x73,160x96,1920x1080 all byte-exact.
Temporary negative control with device-wide synchronization
correctly rejected by bounded gate. Previous sync host copy control
also passed gate, so no claim pinned copies fix a measured stall.
Final OBS32 and OBS33 all-feature CUDA+Rust 8/8 each and installed
module probes pass; CPU OBS32 7/7, default OBS33 6/6.
Generator 10/10, manifest 3/3, planner 2/2, profile 4/4,
adapter 7/7, pinned formatting pass. Evidence:
 /tmp/obs-private-stream.E9OvLY/{32-cuda,33-cuda}-final-test.log
 /tmp/obs-private-stream.E9OvLY/{32-cuda,33-cuda}-final-installed.log
 /tmp/obs-private-stream.E9OvLY/{32-cpu,33-default}-test.log
 /tmp/obs-private-stream.E9OvLY/global-barrier-control.log
 /tmp/obs-cuda-gl-qualification.5eLlfc/test.log
Serialized 1080p host-mediated baseline 11.028ms versus direct
3.443ms; small geometry direct slower. Not an isolated before/after
stream benchmark, no sustained FPS or concurrent NVENC claim.
README, engineering guide, inherited GPU skill updated.
No live install, no push. Next: compact model edge-plane transport
and explicit alpha policy, preserving default output semantics.

## Compact grayscale + alpha transport

Opt-in "compact" ONNX worker mode (default false, independent of
reduced staging). Output is two interleaved bytes per pixel:
already premultiplied gray and alpha, not opaque edge intensity.
Model converts directly to two-byte output; no intermediate
RGBA host output. RenderedFrameProcessor tags output_bpp (2/4)
with source/sample geometry/epoch before fitting private output
slots. Default grayscale processor rejects non-RGBA destination.
Graphics validates exact byte length and texture format, uploads
GS_R8G8, point-expands to independent RGBA8 texrender with module
asset effects/starter-edge-unpack.effect, then uses existing sRGB
aware draw. Preserves gray/alpha bytes at selected processing
geometry; reduced-mode sampling still approximate. Format
transition retires old results; missing effect/failed upload or
expansion live bypass with existing backoff. output_bpp proc
reports actual fresh presented payload, zero unavailable.
No changes to direct CUDA GL, demo semantics, model input or
CUDA tensor transfers; no D3D/Metal graphics qualification.
Extra GPU texture/pass means no automatic VRAM or latency gain.

RED missing mailbox format API. Compact mailbox size, format
validation, default-writer rejection, retirement and RGBA restore
passed. Actual model gray/alpha byte parity, all alpha values in
nonuniform model output test. Initial real shader compilation
failed because 'packed' is reserved in GLSL; renamed edge_alpha.
Actual odd-width 13x23 RG8 upload and GPU expansion exact all 299
pixels with alpha 0..255, wrong upload length/format rejected and
sRGB state restored. Actual OBS normal program output matches
reduced reference, compact reduced/full/small geometry and RGBA
restore. OBS32 CPU 7/7, OBS32 and OBS33 CUDA+Rust/direct 8/8
each, both installed module probes pass, OBS33 default 6/6.
Portable runtime ASan+UBSan+LSan and TSan passed; generator 10/10,
manifest 3/3, matrix 2/2, profile 4/4, adapter 7/7, format 71/71.
 /tmp/obs-compact.hmYddt/{32-cpu-test2,32-cuda-test,33-cuda-test,33-default-test,32-cuda-installed,33-cuda-installed,address,thread}.log
No actual missing-effect injection, cross-platform GPU, whole
512-subset or current hosted claim. No live install.

Extended existing physical benchmark to rotate full/reduced and
RGBA/RG8 (2 warmup + 10 measured cycles each, fixed resources,
compact expansion submission included, no capture/final draw/
GPU completion/production scheduling). RTX2070 SUPER/OBS32,
CUDA12.9/ORT1.23.2 bound private stream PiDiNet160x96, C++:
640x360 full RGBA 3.759ms, RG8 3.683ms; reduced RGBA 2.353ms,
RG8 2.565ms. 1920x1080 full RGBA 10.276ms, RG8 10.340ms;
reduced RGBA 2.901ms, RG8 2.685ms. Output upload bytes halved;
combined readback+upload and frame slot bytes down 25% at same
processing resolution. 1080p full RGBA 16588800 -> reduced
RG8 92160 bytes (180x less, 99.44%). Six warmed CPU slots at
model resolution 360KiB -> 270KiB. Not consistent latency gain.
 /tmp/obs-reduced-benchmark.QOUM8g/test.log
README, guide, inherited GPU skill updated. Next meaningful
audit slice: native YUV processing with exact plane/stride/range
contracts, then general model specifications. No push.

## Native 8-bit YUV exact-frame processing

Extended existing async-video-filter (same registered ID) rather
than adding another feature. Portable NativeVideoLayout describes
active plane rows/offsets for RGBA/BGRA, I420, NV12, I422, I444,
YUY2, YVYU and UYVY. Fixed 1920x1080 bound, 16384 stride bound,
even width/height 420 and even width 422; rejects unknown format,
short plane/stride arrays, null planes, invalid strides. Host
readability and nonoverlap remain caller obligations. Only active
rows copied, padding untouched. Exact-frame pipeline tickets now
carry native format, not BGRA bool; original single-plane API
retained. Same-size format and metadata changes retire previous
work. Native Y'CbCr desaturation preserves Y' and moves Cb/Cr
toward 128 with integer rounding, no RGB conversion, clipping,
range conversion or chroma resampling. Both full and limited
range accepted for 8-bit YUV; RGB remains full-range only.
DEFAULT/SRGB transfer only; unsupported bit depths, alpha YUV,
deinterlace and invalid/zero settings bypass. This is not the
RGB grayscale numeric formula. No changes to model inference,
CUDA interop or rendered GPU filters.

RED missing native format API. Portable tests seven layouts
with distinct padded planes, partial strength, exact timestamp,
forced raw fallback and all active bytes, zero/invalid bypass,
short pointer/stride arrays, same-payload I420/NV12 switch.
Warmed storage exactly seven times active native bytes. At
1080p I420/NV12 20.76MiB vs 55.37MiB RGBA, 62.5% lower
derived pixel capacity (not RSS or FPS claim). Portable full
runtime ASan+UBSan+LSan and TSan passed.

Final generated OBS32 async source+filter 5/5, OBS33 all-feature
default 6/6, OBS32 and OBS33 all-feature CUDA+Rust/direct 8/8
each, both installed CUDA probes pass. Each native run includes
14 format/range actual frame cases (padded input, 50% strength,
exact planes/timestamps/color matrix/range, change range,
disable bypass), and 7 actual OBS program-output checks at
100% desaturation, limited-range BT.709. 21 native YUV cases
per installed probe. Hardware CUDA builds retain existing
model, compact transport, direct GL regressions. Generator
10/10, metadata 3/3, planner 2/2, profile 4/4, adapter 7/7,
format 72/72. Evidence:
 /tmp/obs-yuv.7dvqPY/{32,33-default,32-cuda,33-cuda}-final-test.log
 /tmp/obs-yuv.7dvqPY/{32-cuda,33-cuda}-final-installed.log
 /tmp/obs-yuv.7dvqPY/{runtime-final,address,thread}.log
Docs, localized info and inherited worker skill updated.
No actual camera/decoder device integration, HDR/10-bit,
Windows/macOS graphics, new hosted/full exhaustive matrix,
or measured end-to-end A/V latency claim. No push or live
installation. Next: explicit validated model contracts beyond
fixed PiDiNet, with model-specific preprocessing, output shape,
provider and fallback policies.

## Explicit scalar-image model profiles

Added reusable runtime/model-contract.hpp, stable profile IDs 0
PiDiNet (default/backward compatible) and 1 MODNet. Explicit selected
contract validates one input/output, float32 rank-four NCHW,
names and shape. PiDiNet fixed image/edges contract unchanged.
MODNet dynamic input [-1,3,-1,-1] -> output [-1,1,-1,-1]
validated; concrete batch-one canvas 256x256 in OBS preset.
Reusable MODNet contract accepts dimensions 32..512 aligned32
(other sizes not qualified). Profile chooses BGR /255 or RGB
byte*(2/255)-1 via existing Q8 preprocessing. Same finite scalar
clamp/nearest presentation and source-alpha premultiplication,
compact RG8 output remains possible. MODNet grayscale matte
preview is not subject cutout. Existing ORT session, private CUDA
stream, binding, worker and frame ownership reused. Actual
runtime shape checked on unbound Run, concrete output allocation
for bound Run. Profile change retires prior work and reloads;
invalid profile/mismatched model bypasses. Direct mapped CUDA GL
kernel explicitly rejects non-PiDiNet contract. CPU/CUDA selected
explicitly, no automatic CPU/cloud substitution; CUDA graph may
contain CPU partitions. Not arbitrary model detection, NHWC,
multi-output, recurrent, RGB output or model provenance checking.

Evidence from actual local Sight segmentation_processor.cpp
MODNet preprocessing/shape validation and ONNX graph metadata.
Model ~/.cache/sight-realtime-models/modnet-fp32.onnx under
~/loam, SHA256 07c308cf0fc7e6e8b2065a12ed7fc07e1de8febb7dc7839d7b7f15dd66584df9.
RED missing model-contract.hpp, portable tests names, shapes,
canvas bounds, BGR vs RGB normalization. Added explicit optional
CMake STARTER_TEST_MODNET_MODEL and STARTER_TEST_MODNET_REFERENCE
and local NumPy/ORT CPU oracle tests/modnet-reference.py.
Initial standalone test expected >=100 nonzero gray pixels;
independent non-portrait pattern oracle had only 35, peak 7.
Corrected unjustified coverage assumption; require nontrivial
response and independent per-byte comparison. Actual ORT CPU
1.17.1 and CUDA 1.23.2 outputs byte-exact against separate
Python ORT 1.30 CPU oracle for all 262144 RGBA bytes; bound
CUDA parity within 2 bytes. Compact gray/alpha checked, model
rejected under wrong PiDiNet profile. Actual native filter
program pixels, same-path wrong and unknown profile bypass,
correct PiDiNet recovery tested. No portrait quality claim.

Final generated all-feature OBS32 CPU 7/7, OBS32 CUDA+Rust 8/8,
OBS33 CUDA+Rust 8/8, OBS33 default 6/6, both installed CUDA
module probes pass. Existing direct mapped, YUV, reduced and
compact regressions retained. Generator10/10, metadata3/3,
planner2/2, profile4/4, adapter7/7, format73/73. Evidence:
 /tmp/obs-model-profile.UdMS2w/{32-cpu,32-cuda,33-cuda,33-default}-final-test.log
 /tmp/obs-model-profile.UdMS2w/{32-cuda,33-cuda}-installed.log
 /tmp/obs-model-profile.UdMS2w/reference.rgba
Docs, localized properties and inherited GPU skill updated.
No new full exhaustive/hosted matrix, sanitizer, live install or
push. Next: broaden beyond scalar NCHW with explicit RGB image
output and NHWC contract (existing local AnimeGAN), distinct
output/presentation policy, and separate qualification.

## AnimeGAN NHWC color-image profile

Extended ModelContract with stable profile 2 AnimeGAN Hayao, exact
local dynamic float32 [1,-1,-1,3] NHWC names generator_input:0 ->
generator/G_MODEL/out_layer/Tanh:0, bounded aligned32 canvas
(OBS preset 256x256). Existing profile IDs 0/1 unchanged.
Source evidence: Sight enhancement_processor.cpp and
enhancement_conversion.hpp, actual local model SHA256
5a84ca468f3c4fd891fe8c883a3a507ed3e463f4f059985735f6449dae7590b5.
Q8 byte-domain RGB sampler writes NHWC directly in C++,
normalization (byte/255)*2-1. No CHW temporary, no new Rust
NHWC kernel. Concrete input/output shapes and output channel
count drive ordinary ORT and persistent CUDA bindings, pinned
host allocation and copies (6 float planes combined, 1.5 MiB
at 256x256). Finite output validated before any output write.
Tanh RGB maps to [0,1], clamp, nearest-neighbor expansion,
premultiply by source alpha, round to byte. Input is captured
premultiplied RGB, not straight-color reconstruction; reduced
staging retains approximate sample/alpha policy. Compact RG8
rejected by color session, suppressed in graphics admission
when selected profile is color; stored preference retained and
restored for scalar profiles. Direct mapped kernel still
PiDiNet-only; no arbitrary NHWC graph support or new model
distribution. Existing worker/session/epoch/fallback unchanged.

RED missing AnimeGAN profile API. Portable tests validate
names/layout, concrete shapes, canvas bounds, direct and compact
capabilities, distinct NHWC channel ordering, invalid length,
RGB alpha premultiplication and nonfinite output rejection
without partial writes. Local independent NumPy/ORT1.30 CPU
oracle tests/animegan-reference.py with explicit optional
STARTER_TEST_ANIMEGAN_MODEL and STARTER_TEST_ANIMEGAN_REFERENCE.
Actual Hayao model 256x256 patterned RGB/nonuniform alpha:
64578 colored pixels, CPU ORT1.17.1 262144/262144 byte exact;
CUDA ORT1.23.2 max byte difference 1, 85/86 differing bytes
on OBS32/33 respectively. Bound CUDA parity within 2 on
changing inputs, exact pinned allocation size; wrong MODNet
contract rejected. Native OBS normal RGB program pixels,
compact preference suppression, wrong-profile bypass, and
PiDiNet compact recovery passed.

Final generated all-nine-feature OBS32 CPU7/7, OBS32 CUDA+Rust
8/8, OBS33 CUDA+Rust8/8, OBS33 default6/6, both installed CUDA
probes pass; existing PiDiNet/MODNet, YUV, reduced, direct GL
regressions retained. Portable runtime ASan+UBSan+LSan and
TSan pass. Generator10/10, metadata3/3, planner2/2, profile4/4,
adapter7/7, format73/73. Evidence:
 /tmp/obs-anime.mdNWLD/{32-cpu,32-cuda,33-cuda,33-default}-test.log
 /tmp/obs-anime.mdNWLD/{32-cuda,33-cuda}-installed.log
 /tmp/obs-anime.mdNWLD/{reference.rgba,address.log,thread.log}
README, localized profile selection, guide and inherited skill
updated. No full exhaustive or current hosted matrix, direct
AnimeGAN CUDA GL, HDR, other model canvas sizes, aesthetic
quality, sustained FPS, or live installation claim. Model
weights remain local; verify model-specific usage terms
before distribution. No push. Next: explicitly validated
multi-output image profile (local IAT enhancement) or
direct GPU NHWC kernels, with actual reference qualification.

## IAT multi-output enhancement profile

Stable ModelContract profile 3 accepts two local IAT exports (LOL-v2
low-light and exposure correction); existing 0/1/2 IDs unchanged.
Actual local graph metadata: float32 input [-1,3,-1,-1], exactly
three named outputs mul/add/enhanced with the same dynamic shape.
Validate all three names/type/rank/shape, reject duplicate or
unexpected entries, select enhanced by name regardless of order.
Both ordinary Run and CUDA binding request only enhanced; intermediate
maps can still be computed by the graph. No separate host allocations
or transfers for unrequested maps. Explicit RGB CHW /255, same Q8
sampling (Rust path eligible) and bounded batch-one 256x256 OBS canvas;
other aligned32 sizes unqualified. Output unit-domain RGB, finite
validation, clamp, nearest-neighbor expand, source-alpha premultiplication.
Color output suppresses compact RG8; direct GL still PiDiNet-only.
Reduced staging retains approximate alpha/interpolation semantics.
Upstream normalization evidence:
https://github.com/cuiziteng/Illumination-Adaptive-Transformer/blob/main/IAT_enhance/img_demo.py
Local model digests:
iat_lol_v2.onnx 139d90e61bd8ae71dc7ac00c93a27c242f97876351f288713bc158cb5d04d3e5
iat_exposure.onnx bd16c959a336b99ff15bef071ad6e9b081017241e5575d9e391653b676f2a5c6

RED missing IAT contract API. Portable tests CHW layout, names,
output count/slots, normalization and alpha presentation. Actual
initial OBS32 CPU run failed because local IAT IR10 is unsupported
by ORT1.17.1 (max IR9); did not alter graphs or fall back to CUDA.
Qualified with existing ORT1.23.2 in explicit CPU and CUDA modes
using API17 headers. Independent NumPy/ORT1.30 CPU oracle:
262144 RGBA bytes each; CPU LOL-v2/exposure 1/1 differing
bytes; CUDA 1/7 differing bytes on both SDKs, max absolute
difference 1. Persistent bound parity within 2 with changed
input, selected output pinned payload 1.5MiB combined input/output.
Native program RGB, compact suppression, wrong-profile rejection,
PiDiNet compact restore passed for both models. New optional
test inputs STARTER_TEST_IAT_MODEL/REFERENCE and
STARTER_TEST_IAT_EXPOSURE_MODEL/REFERENCE. Reusable
verify-iat-output-order.py creates temporary actual graph variants:
enhanced first and middle both pass, missing and renamed auxiliary
outputs correctly rejected; original models unchanged.

Final all-nine generated builds: OBS32 CPU7/7, OBS32 CUDA+Rust8/8,
OBS33 CUDA+Rust8/8, OBS33 default6/6, both installed CUDA module
probes pass (both IAT variants each). Existing three profiles and
YUV/direct/reduced/compact regressions retained. Portable runtime
ASan+UBSan+LSan and TSan pass. Generator10/10, metadata3/3,
planner2/2, CI profile4/4, adapter7/7, formatting73/73.
Evidence /tmp/obs-iat.19mlNl/{32-cpu,32-cuda,33-cuda,33-default}-final-test.log,
{32-cuda,33-cuda}-installed.log, output-order.log, address.log,
thread.log, and original 32-cpu-test.log (IR incompatibility).
README, engineering guide, inherited GPU skill and locale updated.
No new hosted/exhaustive matrix, direct IAT GL, actual low-light
quality benchmark, sustained live FPS, model distribution, live
install, or push. Next: generalize direct GPU preprocessing and
presentation kernels for validated NCHW and NHWC color/matte
profiles; qualify real physical-GPU output and lease retirement.

## All validated model profiles on direct CUDA/OpenGL textures

Extend existing opt-in <module>.cuda-gl-edge filter without changing
source ID. Localized title Starter CUDA GL Model Filter; model_profile
selector stable IDs 0 PiDiNet, 1 MODNet, 2 AnimeGAN, 3 IAT, default 0.
Profile changes join the model revision/generation retirement path.
ModelContract::from_id rejects unknown IDs. OnnxEdge exposes selected
profile and output channels to device helper. GPU Q8 resize implements
BGR CHW /255 (PiDiNet), RGB CHW [-1,1] (MODNet), RGB NHWC [-1,1]
(AnimeGAN), RGB CHW /255 (IAT); presentation implements scalar,
NHWC tanh RGB and CHW unit RGB output with source alpha preserved.
Whole output tensor finite scan before result authorization, including
values not sampled by nearest-neighbor presentation. Existing private
stream, mapped lease, graphics/worker ownership, quarantine and live
bypass unchanged. Direct bridge makes no host frame/tensor copies,
and tests verify no pinned host tensor allocation; provider CPU
partitions and internal copies are not ruled out. No new backend,
HDR, canvas or sustained FPS claim.

RED missing contract lookup. Real physical NVIDIA RTX2070 SUPER,
CUDA12.9/ORT1.23.2, OBS32.2.0 and 33.0.3, all five existing local
models: 7 changing premultiplied patterned frames each at 127x73,
160x96, 1920x1080 per model per SDK. 210/210 parity checks pass,
189 exact, 21 maximum byte difference 1. New-profile tolerance 2;
PiDiNet retains 1. PiDiNet stream isolation remains tested; initial
exploratory MODNet isolation failed despite exact first mapped
frame. Do not generalize independence to other graphs. Probe now
takes optional profile ID. Physical probe logs
/tmp/obs-direct-profiles.pUNUMC/{32,33}-{pidinet,modnet,animegan,iat-lol,iat-exposure}.log
and initial modnet-probe.log. Serialized OBS33 1080p warm medians
host/direct ms: PiDiNet 9.076/4.374, MODNet 18.635/11.115,
AnimeGAN 32.643/24.065, IAT LOL-v2 25.310/16.315, exposure
25.590/18.375. Excludes capture and final validation draw/readback;
mixed small-source results; not live FPS or comparison to Rust.

Generated all-nine OBS32 and OBS33 CUDA+Rust 8/8 each, both
installed module probes pass including all four new model-file
cases, actual normal program pixels, invalid profile on same
path, live bypass and PiDiNet restore. Original native resize,
disable/detach/in-flight retirement regressions retained.
OBS33 dependency-free 6/6, portable runtime, generator 10/10,
metadata 3/3, formatting 73/73. Evidence
/tmp/obs-direct-profiles.pUNUMC/{32-cuda,33-cuda,33-default}-test.log
and {32-cuda,33-cuda}-installed.log. No fresh sanitizer or hosted
matrix, deliberate nonfinite GPU injection, fatal CUDA failure,
or actual model quality benchmark. No live install or push.
README, guide, inherited GPU skill and locale updated.

Perceptual SDR color utility (2026-12-01): extracted a portable
C++17 normalized RGB/straight RGBA, OKLab/OKLCH, constant hue/lightness
chroma fit, explicit encoded/linear/OKLab mix, alpha-safe source-over,
distance and contrast header compatible with Colorway bdb6445.
RED missing header, portable runtime passes 216 RGB roundtrips,
reference primary, six gamut cases, invalid inputs and blend cases.
Compared 6144 deterministic gamut/mix/over cases with actual JS
module: byte-exact all. Generator 10/10; generated solid-source,
video-dim, audio-gain OBS33.0.3 Linux software GL CTest5/5, real
module load. Evidence /tmp/starter-color-parity.jmkvFB/.
No native GPU shader implementation or live plugin migration implied.
No install/push. Guide documents units, alpha and hot-path limits.


## Orientation-independent Full HD (2026-12-01)

Shared frame-geometry contract caps both axes at 1920 and area at
2,073,600 pixels, keeping the previous maximum payload per slot.
Portrait now works through native layout, mailbox, preprocessing,
ONNX presentation, dynamic upload and CUDA/GL checks; Rust ABI
bounds match. The test-pattern source clamps width then height;
filters bypass over-budget frames. Model canvas limits unchanged.
RED: 1080x1920 frame-meter offer rejected. GREEN: identical warmed
landscape/portrait payloads (24883200, 49766400, 58060800 bytes
meter/render/async); over-area and metadata-only source rejection,
portrait RGB/CHW parity and NV12 layout checks. Native generated
all-nine OBS33.0.3 default 6/6, CUDA+Rust 8/8, actual portrait
async generation, meter and grayscale worker; generator10/10,
portable ASan/UBSan/LSan pass. Physical RTX2070 SUPER CUDA12.9
ORT1.23.2 mapped probe: 35 portrait frames across five model files
(PiDiNet, MODNet, AnimeGAN, both IAT variants), 28 byte-exact,
7 max difference 1 (AnimeGAN); other existing probe geometries pass.
PiDiNet serialized portrait median host/direct 7.692/3.383 ms,
not live FPS; no new model quality or universal stream isolation
claim. Native generated CUDA filter integration exercised PiDiNet,
other profiles qualified through separate mapped probe. Portrait YUV
layout only, not a native full-size YUV camera capture. No new
Windows/macOS, OBS32, hosted CI, live install or publication.
Evidence /tmp/starter-portrait.8LajE4/. Next: deterministic synthetic
ONNX fixtures with negative/nonfinite output qualification.

## 2026-12-04 — Shared native staged module gate

Candidate branch ci/shared-native-test-gates pins shared engine b3f5169.
Move native library search and isolated profile construction plus exact
named post-stage CTest execution into shared native_sdk/native_ctest.
Preserve the four named runtime/audio/logging/module-load gates, private
staging/signing, asset inventory, Linux feature matrix and legacy paths.
Local 7 native adapter, 10 generator, 3 buildspec, 4 profile, 2 matrix,
7 cache and source privacy tests passed; real Linux OBS32.2.0 headless
module built/installed in disposable tree and all four CTests passed via
the shared gate. /usr/local package metadata was 32.0.1; used distro
32.2.0 config instead, with exact version check intact. Hosted candidate
qualification remains required.

## GPU worker runtime outcome (2026-12-07)

Suite UX FP-06 partial: native Properties refresh and additive
starter_gpu_worker_runtime_v1 report reason and localized status using
generation-tagged atomic render outcome plus existing fresh-result,
rate and model state. Unsupported geometry/color space and drawing
effect, missing target, waiting, stale, disabled, zero-rate, graphics
fault/backoff and optional model loading/error are distinguished.
No processing, fallback, provider selection or resource ownership
changes; no new GPU transfer or blocking status synchronization.
RED generated real module lacks runtime status/procedure; GREEN
disposable gpu-worker-filter generated project 5/5 CTests on Linux
Mesa llvmpipe, including native module fixture and program pixels.
Verified waiting/fresh/stale/disabled/zero-rate/over-budget reasons,
actual non-sRGB source color-space rejection without additional stage,
and native property refresh. The HDR-contract fixture does not
qualify physical HDR pixels/devices. Generator 10/10, source archive
privacy 1/1. Optional ONNX model loading/error, direct CUDA GL
filter, async video filter, gpu-capture, other backends and live
desktop presentation not newly qualified. No migration, install,
or publication. Evidence: /tmp/starter-status.hlVdCs/{red,green}.log.

## 2026-12-10 — Completeness audit reconciliation

The supplied static 178-file snapshot reported no production stubs.
Retain intentional generator metadata tokens, test-only fault injection,
and optional/platform-specific test gates. No functional replacement is
justified by this report. The live checkout is 16a8566; do not confuse
compile/registration with runtime model or desktop qualification.

Hosted shared CI pin b3f5169: December 8 run 48082147514 passed plan,
Linux engine, OBS 32.2.0 qualification and collector. Non-Linux shared
legs were skipped. Legacy run 48082147384 passed format, Linux and
Windows builds; macOS was cancelled. No claim of a complete native matrix.

Fresh disposable generated builds on explicit distro OBS 32.2.0:
minimal 5/5, all nine features 6/6, all nine with CUDA 12.9 sm_75,
ORT API 17 headers and Rust pixels 7/7. Each actual staged module loaded
and passed its isolated module probe. CUDA variant qualifies build,
registration and baseline runtime tests, not fresh physical interop
or model inference: no model/ORT runtime test inputs supplied. Python
generator 10/10, buildspec 3/3, profile 4/4, planner 2/2, cache 7/7,
source privacy 1/1, native adapter 7/7 against exact pinned engine,
SDK identity/invalid manifest 2/2. The pinned-engine fixture initially
omitted its workflow file; corrected. Full explicit SDK configuration
required frontend and Qt package paths, supplied before successful build.
No new full pairwise/exhaustive matrix, Windows/macOS desktop/graphics,
fatal CUDA fault or sanitizer qualification. The optional create()
diagnostic in cuda-gl-edge remains a minor observability improvement,
not a stub; its nullptr failure contract is retained. No live install,
production plugin migration or push. Preserve untracked repomix input.

### CUDA creation diagnostic follow-up

Added the same bounded LOG_ERROR startup diagnostic as the other worker
features. No change to nullptr failure contract, worker ownership or
provider selection. Real generated Linux OBS 32.2.0 module regression
injects one EAGAIN from pthread_create on the test calling thread only;
interposition is confined to the optional CUDA-enabled test executable,
not the installed module or minimal probe. Initial harness symbol was
hidden by compiler defaults; explicit test symbol visibility established
RED (rejected=1, diagnostic=0, failed_proc=0, recovered=1), then GREEN
(rejected=1, diagnostic=1, failed_proc=0, recovered=1). Actual staged
module also passes. CUDA-enabled gpu-worker-filter and minimal native
suites 5/5 each, generator 10/10, source privacy 1/1. No new physical
GPU model inference, sanitizer or non-Linux qualification; no live
installation or publication. Untracked Repomix input preserved.

## Reusable visual showcase — 2026-12-10

Added inherited obs-visual-showcase procedure and standalone Linux
capture tool (scripts/visual-showcase). Generator inheritance red/green
passed (10 tests), source-package privacy test passed. Built the tool
with installed OBS SDK and rendered real installed FFGL baseline,
AddSubtract, Macroblock and Gradient source at 640x360: all four PNGs
nonuniform, all three processed/source outputs distinct from baseline,
three moving clips encoded to multiple WebP frames, static generator
correctly one frame. Native UI lane records the already demonstrated
Aftermarket/Qt Commander disposable-host workflow; a generalized UI
capture driver and new native GUI run are not part of this checkpoint.
No live OBS or plugin code modified. No push.

## Visual showcase recovery audit — 2026-12-13

Applied supplied review to the canonical inherited obs-visual-showcase
skill (original 90416a7). Preserved two lanes, actual plugin and synthetic
fixture requirements, neutral/static exceptions and isolation caveat.
Added explicit prerequisite stop, fresh SDK build and runtime identity,
early starter routing, conditional offscreen GPU fallback, out-of-tree
staging for both lanes, automated-only evidence when vision unavailable,
privacy review and owned cleanup on failures/timeouts. Expanded designed
evaluation cases without changing trigger. No capture tool behavior changed.
Structure validator passed; native Linux /tmp generator 10/10, generated
project skill byte parity and second-generation generator 10/10, actual
CPack privacy 1/1. Initial Windows-mounted scratch run failed 3/10 with
EINVAL from existing atomic no-replace rename; native scratch retry passed.
Retain that no-overwrite contract; bulk capture data can use other storage.
Independent agent behavior, fresh UI/effect captures and non-Linux
qualification not run. No other repository migration, global installation,
live OBS access or push. Existing unrelated untracked directory preserved.

## Skill-suite audit reconciliation — 2026-12-13

Reconciled the supplied OBS Plugin Skill Suite Design review against the
live canonical starter (baseline 6253d13). Scoped the 2,073,600-pixel /
1920-axis contract to the actual bounded frame/transport primitives,
not GPU-only rendering; updated the engineering guide to agree. Split
GPU ownership from conditional readback and neural/CUDA contracts,
clarified composed worker/GPU routing, and linked all four core skills
to a shared blocked-runtime exit rule without relaxing Completion gates.
Added packaging input inventory, moved Windows/macOS adapter guidance
before Completion, preserved authorized focused local checkpoints while
guarding unrelated staged edits, and made asset-worker/native UI examples
portable. Five new designed evaluation scenarios; no independent agent
behavioral evaluation claimed.

Verification: starter generator 10/10 after final edits; disposable
generated project policy/link checks and second-generation generator
10/10; actual CPack synthetic privacy test 1/1; all skill metadata,
Completion markers and relative links checked. No runtime code or
resource limits changed, no 4K/CUDA/native UI qualification claimed.
Existing untracked hypershader directory and Repomix input preserved.
No migration of existing plugins, live installation or push.

## 2026-12-13 — Starter knowledge reconciliation

Reconciled Mat's supplied AI Studio static starter audit (source SHA-256
9f16fb0dd11f3023f8fe58579d6c047c8a16217491527768a4c626437b14be32) with
c858ada. Added starter-only obs-runtime-pinning procedure, provenance
and designed evaluations; existing offline tool remains the mechanism.
Expanded README and inherited engineering guide with actual runtime
ownership/geometry contracts; corrected skill count, baseline versus
shared CI test floor, and routing. Kept shared CI floor at five.
Separately reproduced reserved template-posix-child-test module name
acceptance in both generator and CMake validator, including case variants;
b42f2a6 rejects them with regression coverage. No consumer migration.

Verification: 11 generator, 3 manifest, 10 runtime pin, 2 matrix-plan,
4 CI profile, 7 dependency cache, 1 source-package privacy tests passed;
configured local build and six native CTests passed. Two-generation
generator probe retained exactly seven portable skills, stripped the
starter-only route and maintainer pin tool. Read-only fleet audit verified
33 existing pins across Pluginarium (23), Unscene (2), Streaming Media
(2), HyperShader (1), HyperDSP (5). No consumer source changed.
Skill agent evaluations designed only; optional feature matrix, hosted
CI and native cross-platform qualification not rerun. No installation,
publication or runtime header changes in this cutting.
