# Loam OBS Plugin Starter

A maintained native OBS Studio plugin starter derived from
[obsproject/obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate).
Generate a small native plugin with only the features you select, inherit
tested runtime utilities, and use the shared packaging/qualification
engine when ready. This is a developer template, not an end-user OBS plugin.

## Start here

- [Generate a plugin](#create-a-new-plugin) with validated metadata and an
  atomic no-overwrite generator.
- [Choose native starter features](#composable-native-starter-features):
  audio gain and analysis, rendered and asynchronous video, GPU capture,
  worker presentation, and an optional native scene dock.
- [Use local Rust SIMD](#optional-rust-simd-pixel-core) for reusable
  pixel processing and tensor preparation, or keep the C++ fallback.
- [Run local ONNX models](#optional-local-onnx-image-model-profiles) with explicit
  CPU/CUDA selection, optional persistent CUDA tensors, and the
  [direct NVIDIA OpenGL filter](#direct-cudaopengl-model-filter).
- [Capture real plugin screenshots](skills/obs-visual-showcase/SKILL.md)
  using isolated source/filter rendering, stills, optional animated WebP
  and a contact sheet; reuse native window probes for UI screenshots.
- [Qualify and package](#shared-ci) through pinned shared CI, or retain
  the upstream build path. See the [engineering guide](docs/ENGINEERING_GUIDE.md)
  and [portable skills](skills/README.md) for architecture and lifecycle patterns.

**Current qualification:** native Linux OBS 32.2.0 and 33.0.3, real
libobs loading and installed-module probes, physical NVIDIA CUDA/OpenGL
inference, and dependency-free C++ controls. The current shared CI pin
passed hosted Linux OBS 32.2.0 qualification on December 8, 2026.
Under the previous shared CI pin, hosted Windows x64 and macOS ARM64/Intel
OBS 32.2.0 and 33.0.3 headless loading, audio, logging and package
verification passed. Full graphics/desktop qualification on those hosts
remains separate. Rust, ONNX, and CUDA/OpenGL are opt-in, not requirements
of a minimal plugin. The original upstream OBS 31.1.1
dependency path remains available.

**Which OBS to build against.** OBS rejects plugins compiled against a
newer libobs major/minor than the running OBS, and the failure surfaces as
a module load error rather than a render error. Two distinct pins exist
on purpose: `buildspec.json` retains the legacy upstream **31.1.1**
dependency path, while shared CI exact-pins **32.2.0** and **33.0.3**
(headers with `LIBOBS_API` 32.2 / 33.0). The CMake floor
`STARTER_MIN_LIBOBS_API` defaults to the legacy `buildspec.json`
obs-studio major.minor (`31.1`) and is reported at configure time from the
selected `obs-config.h`. For release builds,
`STARTER_STRICT_LIBOBS_FLOOR=ON` fails configure unless the selected
headers match that floor exactly: older headers are below the supported
floor, and newer headers produce a binary that OBS rejects on older
versions. In practice, build release artifacts against
the **oldest** OBS version you intend to support, and qualify each claimed
version separately — a 33-built binary does not load on 32 or 31.
`python3 tests/test_libobs_version_gate.py` guards this story against
drift.

## Supported Build Environments

| Platform  | Tool   |
|-----------|--------|
| Windows   | Visual Studio 17 2022 |
| macOS     | XCode 16.0 |
| Windows, macOS  | CMake 3.30.5 |
| Ubuntu 24.04 | CMake 3.28.3 |
| Ubuntu 24.04 | `ninja-build` |
| Ubuntu 24.04 | `pkg-config`
| Ubuntu 24.04 | `build-essential` |

## Quick Start

Start with [Create a new plugin](#create-a-new-plugin) and
[Local tests on Linux](#local-tests-on-linux). For the original template
workflow, see the [upstream Quick Start Guide](https://github.com/obsproject/obs-plugintemplate/wiki/Quick-Start-Guide).

## Documentation

The maintained starter is documented here, in the [engineering guide](docs/ENGINEERING_GUIDE.md), and in [repository-local skills](skills/README.md). The [upstream Plugin Template Wiki](https://github.com/obsproject/obs-plugintemplate/wiki) remains useful for the original build and release workflow.

Suggested reading to get up and running:

* [Getting started](https://github.com/obsproject/obs-plugintemplate/wiki/Getting-Started)
* [Build system requirements](https://github.com/obsproject/obs-plugintemplate/wiki/Build-System-Requirements)
* [Build system options](https://github.com/obsproject/obs-plugintemplate/wiki/CMake-Build-System-Options)

## GitHub Actions & CI

Default GitHub Actions workflows are available for the following repository actions:

* `push`: Run on pushes to `master`, `main`, or `release/**`, and on tag pushes.
* `pr-pull`: Run for pull requests targeting `master` or `main`, excluding Markdown-only changes; also supports manual dispatch.
* `dispatch`: Run when triggered by the workflow dispatch in GitHub's user interface.
* `build-project`: Builds the actual project and is triggered by other workflows.
* `check-format`: Calls the immutable shared-CI formatting workflow to check all tracked C/C++/CUDA and CMake files with pinned clang-format 19.1.1 and gersemi 0.21.0.

The workflows make use of GitHub repository actions (contained in `.github/actions`) and build scripts (contained in `.github/scripts`) which are not needed for local development, but might need to be adjusted if additional/different steps are required to build the plugin.

### Retrieving build artifacts

Download artifacts from the Actions run. The legacy build requests
installer packaging on pushes and on PRs labeled `Seeking Testers`;
Windows packaging produces a ZIP. [Shared CI](#shared-ci) produces
qualification archives separately from the legacy release workflow.

### Building a Release

Push a tag of the form `X.Y.Z`, `X.Y.Z-beta` or `X.Y.Z-rc`, with
an optional numeric suffix for `beta` or `rc` (e.g., `23.4.5-beta2`).
After a successful legacy build, the tag workflow creates a draft release
with the generated packages and checksums. The tag gate does not check
which branch contains the tagged commit.

## Signing and Notarizing on macOS

Basic concepts of codesigning and notarization on macOS are explained in the corresponding [Wiki article](https://github.com/obsproject/obs-plugintemplate/wiki/Codesigning-On-macOS) which has a specific section for the [GitHub Actions setup](https://github.com/obsproject/obs-plugintemplate/wiki/Codesigning-On-macOS#setting-up-code-signing-for-github-actions).

## Loam starter extensions

This maintained starter adds a checked project generator and an opt-in
shared CI qualification path. The original template's Windows/macOS
bootstrap and release workflows remain available with the OBS 31.1.1
dependency pin. See [Shared CI](#shared-ci) for hosted qualification status.

### Create a new plugin

From a Git checkout of this template (Python 3.11+, Git, CMake 3.28+):

    python3 scripts/init-plugin.py ../my-native-filter \
      --name my-native-filter --display-name "My Native Filter" \
      --author "Example Developer" --email dev@example.com \
      --website https://example.com --bundle-id org.example.nativefilter

The generator copies the tracked starter files (not build products or
repository history) into a private temporary directory alongside the
destination, validates the manifest, sets English locale strings and
shared workflow identity, then publishes the complete directory with an
atomic no-replace rename. Untracked files inside inherited template roots
are not copied; the generator prints a warning listing them so a
pre-commit smoke run does not silently diverge from committed generation.
Template-only skill-evaluation coverage stays with the starter. An existing destination, including a dangling
symlink or a directory created concurrently, is never replaced. Copy
failures leave no partial destination. The destination parent must exist
and be trusted; unsupported no-replace rename APIs fail closed. Windows
and macOS implementations are not yet runtime-qualified. Initialize your
own Git repository after generating. See the composable features below.

### Build manifest

`buildspec.schema.json` is the structural JSON Schema for editor tooling
and the shared feature registry. The same native CMake validator runs
during generation and before project configuration:

```sh
cmake -DBUILDSPEC_FILE="$PWD/buildspec.json" -P scripts/validate-buildspec.cmake
python3 tests/test_buildspec.py
```

Required fields include module/display identity, description, author,
contact, version, bundle ID, pinned dependency URLs and SHA-256 hashes,
and versioned feature selection. Versions are three canonical numeric
components (0–65535 each); use optional `--version 2.4.19` when generating.
The executable validator additionally rejects reserved target/device
names, unsafe ASCII controls and expansion characters, and unsafe
dependency version paths. The generator also rejects duplicate JSON
keys and Unicode control/format characters in supplied metadata.
The CMake JSON parser is not a strict duplicate-key/Unicode validator;
the structural schema is not a complete security sandbox or a guarantee
of dependency authenticity. Do not treat a manifest from an untrusted
repository as safe executable input.

### Local tests on Linux

Install compatible OBS development headers, CMake 3.28+, Ninja and Xvfb.

    cmake --preset ubuntu-x86_64 -DENABLE_TESTS=ON
    cmake --build --preset ubuntu-x86_64
    xvfb-run -a ctest --test-dir build_x86_64 --output-on-failure --no-tests=error
    python3 tests/test_init.py
    python3 tests/test_buildspec.py

Use an explicit SDK config with `-Dlibobs_DIR=/path/to/sdk/lib/cmake/libobs`
to select a different installed SDK. Do not replace the system's runtime
libraries. The baseline suite checks logging format and allocation failure,
portable runtime primitives, real libobs audio handoff, and real module
load/init/unload with localized metadata. Selected features can exercise
additional media or widget paths; the suite does not certify the full OBS
desktop or hardware behavior.

December 10 completeness follow-up: disposable generated projects with
explicit Linux OBS 32.2.0 passed 5/5 minimal, 6/6 all nine features, and
7/7 all nine with optional CUDA/ONNX and Rust support, including staged
module loading. These runs did not supply model/runtime inputs, so the
CUDA result does not establish fresh physical GPU inference. Generator,
manifest, planner, cache, source privacy, pinned adapter and SDK identity
checks passed 36/36. The subsequent CUDA startup-diagnostic regression
and minimal native suites passed 5/5 each.

### Shared CI

The **Shared OBS starter qualification** workflow
uses the existing [obs-plugin-ci](https://github.com/myrqyry/obs-plugin-ci)
engine at immutable revision [`b3f5169`](https://github.com/myrqyry/obs-plugin-ci/commit/b3f51698af8ba4019a5f567d9565617abaa3ab71).
[Hosted run 48082147514](https://github.com/myrqyry/obs-plugin/actions/runs/48082147514)
passed the Linux OBS 32.2.0 engine, qualification and collector on
December 8, 2026. The non-Linux shared legs were not selected.
The corresponding [legacy run 48082147384](https://github.com/myrqyry/obs-plugin/actions/runs/48082147384)
passed formatting, Linux and Windows builds; macOS was cancelled.
See previous-pin native runs below for historical evidence.
PRs and pushes for `main` or `master` target Linux OBS 32.2.0, excluding
Markdown-only changes. Manual dispatch defaults to Linux
OBS 32.2.0 and 33.0.3. Linux uses fingerprinted SDK caching, and each
leg verifies its staged module with matching libobs before packaging.
The workflow includes the GPL license and locale data in checksum-verified
test archives; it does not publish a release. Under the previous `d6f3a2e`
pin, hosted Linux OBS 32.2.0 passed Rust-enabled focused qualification
([run 46582604284](https://github.com/myrqyry/obs-plugin/actions/runs/46582604284));
hosted Linux OBS 33 remains separate. The legacy workflow remains
available while the replacement platform contracts are qualified.

The default Linux matrix (both local and hosted) is pairwise:
minimal, all features, every singleton and every all-but-one
configuration. For nine features this is 20 builds instead of 512.
For each pair, all four on/off combinations occur, and every individual
feature is tested in isolation and omitted from a full composition.
This does not exhaust higher-order combinations or every isolated
two-feature pipeline. Select a specific feature name with
`linux-feature-focus` to test its isolated pairings, or explicitly
select `all` for exhaustive qualification. The equivalent local
environment variable is `OBS_TEMPLATE_MATRIX_FOCUS` (unset or
`pairwise` selects the default). Exhaustive runs can exceed hosted
job time limits. Pairwise is the shipped default because the starter's
risk is feature-composition breakage (missing registration, leaked
optional dependency), which pairwise witnesses directly; higher-order
interactions remain the explicit `all` opt-in and are not claimed by
the default. Set `linux-rust-pixels: true` in manual dispatch to
install the pinned Rust 1.93.1 toolchain and test opt-in generated
modules; the base package remains dependency-free C++.
ONNX/CUDA hardware qualification stays separate and explicitly local,
with trusted model and runtime paths.

For an opt-in native qualification run, choose `profile: full` and
optionally restrict `targets` to comma-separated `windows-x64`,
`macos-arm64`, and/or `macos-x86_64`; `obs-versions` can select
`32.2.0` or `33.0.3`. For a native-only target selection the aggregate Linux collector is disabled;
all selected native legs still independently verify their archives.
The pinned engine owns SDK acquisition, native generation, archive
verification, architecture checks and macOS ad-hoc signing.
The starter's native adapter enables `STARTER_ENABLE_HEADLESS_TESTS`
and requires four CTests: `runtime-primitives`, `logging-format`,
`runtime-obs-audio`, and `module-load`. The pinned engine supplies the
SDK/dependency loader paths and isolated profile environment and runs
exactly these CTests in `RelWithDebInfo`.
The module probe opens the privately staged module and checks locale
metadata and selected/unselected registration. The native stage is
published only when every required test passes; missing, skipped,
disabled or failed tests are rejected by the shared inventory and JUnit
gate. The macOS probe uses an ad-hoc signed staged bundle. This tests libobs and
audio without creating a graphics context or starting the OBS
desktop. Full video, Qt frontend and hardware tests remain separate.
The current pinned gate passed all four staged tests locally on Linux with
OBS 32.2.0. Under the previous pin, [hosted OBS 32 native run 46589009116](https://github.com/myrqyry/obs-plugin/actions/runs/46589009116)
passed on Windows x64, Apple Silicon and Intel macOS, including headless
tests and native packaging. [Hosted OBS 33 native run 46657913492](https://github.com/myrqyry/obs-plugin/actions/runs/46657913492)
passed the same three native targets at starter revision `9a6727f`.

The native adapter sets `STARTER_EXTERNAL_SDK_VERSION` to the selected
exact OBS version. Supply explicit `libobs_DIR` and (when needed)
`obs-frontend-api_DIR` and `Qt6_DIR` package locations. It refuses absent,
incompatible or redirected package configs instead of invoking the legacy
OBS 31.1.1 downloader. `STARTER_SHARED_PACKAGE=ON` suppresses legacy
PDB/dSYM/installer side effects for the shared staging contract. Windows
archives use the selected legacy or modern binary location (not both);
macOS uses the actual installed plugin bundle structure. Each contains
the exact resource tree and LICENSE. The adapter rejects changed or
unexpected files and symbolic links. No legacy release workflow is removed.

Local contract tests with the exact pinned engine:
```sh
OBS_CI_ENGINE_ROOT=/path/to/pinned/obs-plugin-ci python3 tests/test_native_adapter.py
```
The suite covers six target/version layouts, planner selection, SDK paths,
and gate rejection cases. These fixtures do not compile or load native
target binaries; see the qualification evidence above.

For any plugin with additional assets or registration behavior, extend the
caller-specific stage and runtime checks rather than relying on this empty
starter's test count.

### Engineering knowledge from our plugin ecosystem

The [native engineering guide](docs/ENGINEERING_GUIDE.md) distills the
OBS-specific Meristem skills and proven plugin architecture patterns.
It is included in newly generated projects. The local
[extraction record](docs/PATTERN_SOURCES.md) records the source revisions
and verification boundaries; it is not copied into generated projects.
Run the isolated real CPack privacy regression on Linux with
`python3 tests/test_source_package.py` (or set OBS_TEMPLATE_LIBOBS_DIR
to the matching SDK CMake package). It verifies synthetic ignored-state
exclusions and positive public source controls; it is not a complete
secret scanner or a blanket source distribution safety claim.

### Repository-local agent skills

See [skills/README.md](skills/README.md) for seven portable OBS development
skills. The canonical starter also has maintenance and fleet-pinning skills;
the generator inherits only the seven portable skills and routes agents
through the generated AGENTS.md.
`tests/test_evals_consistency.py` keeps the designed cases in
`skills/EVALS.md` aligned with the repository-local skills that actually
exist.
This is a repository-local convention, not a global skill installation.

### Composable native starter features

Pass repeatable `--feature` arguments to `scripts/init-plugin.py`, for example:

```sh
python3 scripts/init-plugin.py ../example-plugin --name example-plugin \
  --display-name "Example Plugin" --author "Developer" \
  --email dev@example.com --website https://example.com \
  --bundle-id org.example.plugin --feature audio-gain --feature audio-analysis --feature solid-source --feature video-dim \
  --feature native-dock --feature async-video --feature async-video-filter --feature gpu-capture --feature gpu-worker-filter
```

| Feature | Registered type | Behavior |
| --- | --- | --- |
| `async-video` | Asynchronous video input, `<module>.async-video` | Worker-generated animated RGBA pattern, configurable resolution/rate, visibility-aware lifecycle and native status proc |
| `async-video-filter` | Asynchronous video filter, `<module>.async-video-filter` | Worker desaturation with exact prior-frame identity, bounded raw fallback, zero-strength/unsupported-format bypass |
| `gpu-capture` | Rendered-video filter, `<module>.gpu-capture` | Delayed GPU staging, owned CPU frames, worker RGBA measurement, SDR passthrough |
| `gpu-worker-filter` | Rendered-video filter, `<module>.gpu-worker-filter` | Rate-limited GPU capture, owned CPU processing, reusable texture upload and fresh-result presentation |
| `audio-analysis` | Audio filter, `<module>.audio-analysis` | Non-destructive asynchronous block peak/RMS, bounded latest-block handoff, fresh/invalid diagnostics and optional native proc |
| `audio-gain` | Audio filter, `<module>.audio-gain` | Planar float gain, default unity, -60 to +24 dB, block-level control publication (not a limiter or smoothed automation) |
| `solid-source` | Video input, `<module>.solid-source` | Opaque configurable color, dimensions 1–4096, coherent settings, OBS solid effect |
| `video-dim` | Video filter, `<module>.video-dim` | SDR RGB multiplier 0–1, native effect, alpha retained, unity and missing-effect passthrough; HDR bypass policy |
| `native-dock` | OBS frontend dock, `<module>.native-dock` | Scene Inspector with program scene name, event updates and manual refresh; native Docks menu and saved layout |

Omit `--feature` for the original minimal module. Only native-dock
requires Qt6 Widgets and the matching obs-frontend-api SDK; other
features use libobs only. No model runtime is added. The manifest is
`buildspec.json` → `starter`, with numeric `schemaVersion: 1` and a unique
array of known feature names. CMake validates it independently of the
generator, reconfigures on changes, and compiles only the selected files.
The generated source keeps the feature recipes available for extension.
Source IDs derive from the module name; do not rename a published ID
without a deliberate scene migration.

`python3 tests/test_feature_matrix.py` exercises the [selected matrix profile](#shared-ci)
in isolated Linux build/install directories using the actual libobs audio
filter chain and OpenGL pixel readback. The shared Linux caller runs it
against its selected SDK. For a relocated Linux SDK, set
`OBS_TEMPLATE_LIBOBS_DIR` to its CMake libobs package and set the matching
loader library paths; direct native tests can set `STARTER_TEST_SDK_PREFIX`
to the SDK root at configure time and run the staged probe from that root.
The harness verifies actual SDK graphics data rather than system effects.
This is not evidence of Windows/macOS runtime
or hardware rendering qualification. Use the feature-specific skills and
add tests for any behavior introduced by a derived project.

### Asynchronous video source archetype

Generate with `--feature async-video` and add **Starter Async Video** as
an OBS input. The source emits an opaque moving RGBA stripe pattern with
a configurable color, width/height (16–1920 each, area capped at 2,073,600 pixels by reducing height), and requested
rate (1–60 FPS). Defaults are 640×360 at 30 FPS. This is a working CPU
frame producer, not a camera, decoder, diffusion model, or GPU capture
implementation.

One worker owns and reuses the pixel buffer (up to 7.91 MiB of requested
RGBA pixel storage at 1920×1080, excluding vector capacity overhead and
OBS's separate frame cache). It never keeps pointers into other sources
or calls graphics APIs. The worker calls `obs_source_output_video` with
a complete frame and explicit byte stride; the inspected matching libobs
copies that data before returning. Producer storage may then be reused.
The source opts into OBS unbuffered asynchronous presentation for this
video-only use case. Use OBS's normal buffered/timestamp-aware policy
when adapting this recipe to synchronized audio and video.

Settings, visibility, and enable changes advance a coherent control
revision; the worker alone clears retired cached frames with a null
submission, then applies the new revision. A change concurrent with
a submission can allow one old frame to reach OBS before the flush;
this is not an atomic display cut. The control mutex is never held
across an OBS call (the video tick can invoke other plugins under host
locks). Hidden or disabled sources become idle after the worker
acknowledges the flush. The worker waits interruptibly, does not
burst missed deadlines, and joins on destruction. Allocation failure
pauses production until another control revision. Requested FPS is
not a measured presentation guarantee.

For native status, hold a strong reference to the exact source and call
`starter_async_video_status_v1` using its OBS procedure handler.
Outputs: `running` (current active revision has submitted),
`idle` (hidden/disabled revision has been cleared), `failed` (worker
allocation failure), `submissions` (lifetime submission attempts), and
`age_ms` (monotonic age of the most recent current-revision submission,
or -1). A submission attempt is not confirmation of frame presentation.
Read age separately to assess progress; do not call from an audio
real-time callback. Missing proc means provider absent.

The native regression consumes real libobs async frames, verifies
RGBA content/stripe motion and strictly increasing timestamps, changes
resolution/color while retaining an old libobs frame, and checks
hidden/disabled idle, resume and shutdown.
Unlike a direct GPU texture producer, this CPU source does not require
a custom frame-pool or GPU fence ABI.

### Optional Rust SIMD pixel core

The default starter remains C/C++ and does not discover or invoke Rust.
On native Linux x86_64, generated projects using `gpu-capture`, `gpu-worker-filter`, or
`async-video-filter` can explicitly enable the dependency-free Rust
pixel library with:

```sh
cmake --preset ubuntu-x86_64 -DENABLE_TESTS=ON -DSTARTER_ENABLE_RUST_PIXELS=ON
cmake --build --preset ubuntu-x86_64
xvfb-run -a ctest --test-dir build_x86_64 --output-on-failure
```

Requires an installed rustup 1.93.1 toolchain with
x86_64-unknown-linux-gnu std. The build uses rustup run and a pinned
rustc command, not Cargo dependency resolution or native-CPU flags.
Other platforms/cross compilation are rejected for this opt-in;
their existing C++ path remains available. Rust is statically linked
only into modules selecting a consumer, and ABI/standard-library
symbols are hidden. Linker section elimination removes unused code.
There is still a binary-size cost from the Rust standard library.

The C ABI lives in `src/runtime/pixel-kernels.h`, and C++ wrappers in
`pixel-kernels.hpp`. Rust uses runtime AVX2 detection (including OS
support) and a scalar fallback, not a whole-library AVX2 requirement.
It provides packed RGBA/BGRA channel sums and adjustable desaturation
with exactly the original integer rounding and alpha. Internal
callers already own valid disjoint buffers; the ABI rejects null,
invalid length, out-of-range strength/order, numeric overflow,
misalignment of sum output and overlap. Numeric validation cannot
prove allocation provenance; valid accessible storage is a caller
obligation. No pointers cross the call lifetime. No GPU API or OBS
callback ownership is moved into Rust. No worker-side heap allocation
is required for the kernels. The first dispatch is warmed by module
load. A rejected kernel call falls back to the C++ reference for the
already-validated internal frames.

Rust unit tests and direct C ABI parity run with CTest in opt-in
builds. The tests exercise all strengths and channel orders, unaligned
buffers, odd vector tails, invalid arguments, exact 1080p parity and
the integer reciprocal across its full input domain. Native integration
tests use the actual installed modules. Explicit local matrix:
`OBS_TEMPLATE_RUST_PIXELS=1 OBS_TEMPLATE_MATRIX_FOCUS=gpu-capture python3 tests/test_feature_matrix.py`
with matching SDK/loader environment. The default hosted CI remains C++ and uses the pairwise feature profile.
Opt-in hosted Rust qualification is selected with `linux-rust-pixels: true`;
the generated-feature matrix enables Rust while the base package stays C++.

Repeat the isolated benchmark after building the Rust archive:
```sh
c++ -O3 -std=c++17 -DSTARTER_RUST_PIXELS -Isrc tests/benchmark_pixels.cpp \
  build_x86_64/libstarter_pixels.a -ldl -lpthread -lm -o /tmp/starter-pixel-bench
/tmp/starter-pixel-bench
```
Use `-march=native` only for an explicitly host-tuned benchmark of the
C++ reference, not the distributable Rust archive. The benchmark checks
exact outputs and reports median of five groups of 100 calls, not OBS
render latency or sustained real-time performance. ARM NEON and native
Windows/macOS integration require separate implementation/qualification.

### Reusable RGB and model-tensor preprocessing

The CPU worker can include `src/runtime/pixel-preprocess.hpp` and call
`pixels::resize_rgb(ImageView, RgbView)` or
`pixels::tensor(ImageView, TensorView, Norm)`. These are synchronous
caller-owned-buffer operations, not an inference engine. The existing
C++ implementations remain available when Rust is off; the optional
Rust path uses runtime AVX2 for RGB packing, bilinear interpolation and
fused CHW normalization, with scalar tails and non-AVX2 fallback.
The model-specific consumer must call these kernels explicitly; the
existing capture filter does not create tensors for no consumer.

The versioned C ABI (`starter_pixels_resize_rgb_v1` and
`starter_pixels_tensor_v1`) accepts strided RGBA/BGRA bytes and produces
canonical RGB24 or packed float32 CHW. Each axis is 1–1920, area at most 2,073,600 pixels,
row stride at most 16384 bytes. Lengths must cover all active
pixels including intermediate row padding, but need not include
final row padding. Input bytes within the accessed span must be
initialized. Output storage may be uninitialized; only active bytes
or float elements are written. Source/destination accessed spans
must be valid and nonoverlapping. Invalid sizes, alignment, overlap,
format order or normalization coefficients are rejected before writes.
No allocation or pointer retention in the kernels.

Resize uses half-pixel centers, clamped edges, Q8 coordinate weights
rounded to nearest 1/256 and a single rounded integer RGB byte result.
It is byte-domain bilinear, not antialiased downsampling, linear-light
resampling, YUV conversion, HDR conversion or alpha unpremultiplication.
Alpha is discarded. Tensor normalization is
`resized_byte * scale[channel] + bias[channel]` in float32, with
three independent coefficients of each kind (finite, magnitude <=1e6).
Tensor length is measured in float elements; layout is R plane,
G plane, B plane. The resize rounding is identical in separate and
fused paths. Adapt these choices to the actual model contract:
e.g. do not silently substitute this quantized resize when a model
expects unrounded float interpolation, antialiasing, letterboxing,
NHWC, or another color/normalization policy.

Run the native tests for the selected C++ or Rust mode. Besides
strided, unaligned, invalid-input and scalar/SIMD parity tests, the
GPU capture fixture copies an actual staged texture into owned
storage, unmaps/releases graphics, and runs a CPU worker tensor
conversion. This is a test-only integration, not live inference.
The benchmark `tests/benchmark_preprocess.cpp` measures RGB resize
alone, separate RGB/normalization stages, and fused Rust tensor
output. Build with `-O3 -ffp-contract=off -DSTARTER_RUST_PIXELS -Isrc`
and the same archive/link libraries as the pixel benchmark above.
Use the actual model's preprocessing and total pipeline measurements
before selecting a production backend.

### Rendered-video capture and worker archetype

Generate with `--feature gpu-capture` and attach **Starter GPU Capture**
to a rendered OBS source. Select 0–10 capture samples per second
(default 5; 0 disables capture). This is an SDR capture and diagnostics
filter, not an inference model, a recorder, or an output frame processor.
The native source remains visible and is not retimed by worker progress.

For a capture sample, the filter renders its immediate upstream target
once into a reusable RGBA texrender, draws that texture with
premultiplied-alpha compositing, then stages it. Other draws bypass
normally. Only GS_CS_SRGB input/output, nonzero dimensions up to
1920 pixels per axis, a 2,073,600-pixel area limit, and a usable default effect are accepted. Unsupported inputs
bypass rather than being silently converted or downscaled. GPU handles
are owned by the graphics-context lane, and destruction takes that
context explicitly. One outstanding staging surface is mapped on a
later render invocation at least 16 ms after the stage, with at most
one map attempt per draw. A successful map is copied row by row into
an owned latest-frame mailbox and unmapped before returning. The
worker never receives a mapped pointer or performs a graphics call.

Three independently owned CPU slots allocate on first use and fit
the accepted geometry, up to 23.73 MiB at 1080p, plus a render texture
and staging surface
(7.91 MiB nominal pixel payload each at maximum dimensions; actual
backend allocation/stride may differ). Old unread CPU frames may be
superseded. Accepted captures wake the semaphore-driven worker, which publishes a small coherent
RGBA channel-mean snapshot. Values are arithmetic averages of the
captured RGBA bytes (0–255, including the captured premultiplied-alpha
representation); they are not linear-light luminance or a colorimetry
measurement. A generation guard rejects retired results after rate,
enable, detach, resize or unsupported-input transitions. Conditional
generation retirement prevents a graphics reconfiguration from adopting
a newer concurrent control revision. Readings expire at 1.5 seconds
from the stage invocation. Observable allocation, begin, or map/copy
failures invalidate results and back off for one second before retry.

This uses the portable OBS staging API, which offers no completion
fence/readiness query and whose map operation may block in both
OpenGL and D3D11. Delaying and rate-limiting staging reduces the
frequency of readback, but does not guarantee nonblocking rendering.
`gs_stage_texture` returns void; a staged count is a submission
attempt, not a driver-verified successful transfer, and map success
does not independently certify that the preceding stage succeeded.
Do not make a GPU latency/throughput guarantee without measuring the
actual backend. The portable CPU handoff is not GPU zero-copy.

With a strong reference to the filter, call
`starter_gpu_capture_v1` on its OBS procedure handler. Outputs:
`available` (bool), `sequence`, `width`, `height`, `age_ms`, `staged`,
`mapped`, `failures`, `superseded`, `rate` (int), and `red`, `green`,
`blue`, `alpha` (float/double calldata). Read age and availability,
not just the counters. Counters are independent lifetime observations;
mapped means an accepted CPU copy, not proof of visual presentation.
Missing proc means no provider. Call outside real-time audio callbacks.

Tests verify actual stage/map bytes, unchanged opaque and translucent
rendered pixels, resize/disable/detach, zero-rate and oversized bypass,
normal OBS program output, and native composition with solid-source,
video-dim, and async-video. The program-output fixture explicitly uses
BGRA; the staging texture uses RGBA, and tests assert each separately.

### Rendered-video worker and texture presentation

Generate with `--feature gpu-worker-filter` and attach **Starter GPU
Worker Filter** to a rendered OBS source. This is a complete native
SDR capture-to-worker-to-texture demonstration, using full-strength
byte-domain desaturation with preserved alpha. Choose 0–10 samples
per second (default 5); zero bypasses. The optional Rust pixel library
accelerates the CPU kernel when enabled; C++ remains the default.

The graphics lane renders the immediate upstream target into a reusable
RGBA texrender at the selected sampling cadence, stages it, and maps
one pending capture on a later render invocation at least 16 ms later.
It copies active rows into independently owned CPU slots before
unmapping. Accepted captures wake the CPU worker, which publishes processed bytes
to a second latest-value mailbox. No OBS or graphics call occurs on
that worker. The graphics lane accepts a compatible fresh result,
copies active rows into a reusable dynamic RGBA texture using
map/unmap, and rechecks the capture generation and age before drawing.
The capture and presentation helpers in `src/runtime/rendered-rgba.hpp`
also share the capture filter's rendering contract.

A processed frame may be shown repeatedly until a newer one is ready,
but expires 350 ms after the stage invocation. Missing, expired or
retired results draw the live upstream source instead. The filter
retires work on observed geometry, target, control, enable/detach and
unsupported-color transitions; a transition racing an already
submitted draw cannot retract that draw. This is a latest-result
presentation policy, not an exact-frame timeline or A/V sync policy.
At low sampling rates, live fallback between processed samples is
expected. Only GS_CS_SRGB and frames within the full-HD area/axis budget are supported.
Alpha representation is the captured premultiplied RGBA bytes.

Two triples of independently owned CPU slots allocate to accepted
geometry, up to 47.46 MiB at 1080p; the render texture, stage and
dynamic upload texture add backend-dependent graphics storage. After
slot warmup, stable byte-size inputs reuse the same CPU allocations. Unread frames or results may
be superseded. GPU allocation or observable map failures retire the
result and back off for one second. Texture allocations, map admission,
worker completion and draw submissions are distinct observations.
Portable OBS stage/map/unmap and texture map/unmap do not establish a
nonblocking GPU transfer or GPU completion fence. Measure the actual
backend before selecting a latency-sensitive production policy.

The `starter_gpu_worker_v1` procedure reports `available`, `sequence`,
`width`, `height`, `age_ms`, `staged`, `mapped`, `completed`, `uploads`,
`allocations`, `draws`, `failures`, `superseded`, `replaced` and `rate`.
Use it with a strong reference to the filter, outside real-time audio
callbacks. Availability describes the fresh result submitted by this
filter, not confirmed display presentation. Counters are independent
lifetime observations. This demonstration does not run a neural model;
replace the processing kernel and validate the actual model contract,
memory budget and output timing for a derived implementation.

Native filter Properties show the runtime outcome on open and on
**Refresh runtime status**. The additive `starter_gpu_worker_runtime_v1`
procedure returns a stable reason string and localized status text.
Disabled and zero-rate processing, selected-model loading/error,
unsupported frame geometry, unsupported color space, missing drawing
effect or target, graphics fault, waiting, stale result and fresh
result submission are distinguished. In particular, this worker accepts
SDR sRGB input and render space only, and bypasses other color spaces.
The render observation is tagged with the existing pipeline generation,
and a previously submitted result cannot be described as fresh after
expiry. The status is a point-in-time diagnostic, not proof of continuous
processing, display scanout or hardware inference. No GPU readback,
blocking lock, or logging is added for status publication; the original
counters and procedure remain unchanged.

### Optional local ONNX image model profiles

The gpu-worker-filter can execute real local PiDiNet, MODNet,
AnimeGAN or IAT models rather than its demonstration desaturation. These are
explicitly selected, validated image profiles for native Linux, not
automatic discovery of arbitrary ONNX semantics.
The default build requires neither ONNX Runtime nor model files.

Select `--feature gpu-worker-filter` when generating, then configure
with `-DSTARTER_ENABLE_ONNX_EDGE=ON` and
`-DSTARTER_ONNX_INCLUDE_DIR=/absolute/path/to/ort-1.17.1/include`.
The integration uses the qualified ONNX Runtime C API 17 header and
dynamically resolves that API in the explicitly selected runtime.
It has no hard shared-library dependency on ONNX Runtime. For the
optional SIMD preprocessing also enable `STARTER_ENABLE_RUST_PIXELS`.
Before launching OBS set `STARTER_ONNX_RUNTIME` to the absolute path of
a trusted installed ONNX Runtime shared library; its provider and CUDA
dependencies must already be resolvable by the process. Runtime code
paths cannot be selected from scene settings. Use trusted local models;
ONNX loading is not a sandbox for untrusted graphs or external data.

Choose a trusted ONNX model and its matching **Model profile**.
PiDiNet (profile 0, default for existing scenes) expects a fixed-shape model.
The model contract is exactly one float32 `image` input [1,3,H,W]
and one float32 `edges` output [1,1,H,W]; fixed H/W multiples of 8
within 8–384 and 8–640 respectively. The Neural Field Notes exports
use BGR CHW normalized to [0,1]. Input sampling uses the documented
half-pixel Q8 bilinear byte-domain resize, including stretch to model
shape. Output is clamped finite edge probability, nearest-neighbor
upsampled to source geometry, premultiplied by preserved source alpha.
This is a grayscale edge visualization, not a segmentation matte.

MODNet (profile 1) expects the dynamic Xenova-style float32
`input` [-1,3,-1,-1] and `output` [-1,1,-1,-1] export.
The OBS preset uses batch 1 and a bounded 256×256 stretched canvas.
The reusable C++ ModelContract supports explicit MODNet canvas sizes
32–512 per axis, multiples of 32; other sizes are not qualified here.
RGB CHW is normalized with `byte * (2/255) - 1`. The same finite
scalar output validation, nearest-neighbor expansion and original
source-alpha premultiplication produce a **grayscale matte preview**,
not a subject cutout or a replacement alpha channel. Compact RG8
output and optional reduced staging retain their existing contracts.
AnimeGAN Hayao (profile 2) expects the actual local dynamic float32
NHWC export `generator_input:0` [1,-1,-1,3] ->
`generator/G_MODEL/out_layer/Tanh:0` [1,-1,-1,3].
The OBS preset stretches captured pixels to a bounded 256×256 canvas,
using Q8 byte-domain sampling and RGB normalization
`(byte / 255) * 2 - 1`. NHWC is written directly without an intermediate
CHW tensor. The selected graph produces three RGB tanh channels;
clamp each finite channel after mapping (value+1)/2 to [0,1],
nearest-neighbor expand and premultiply by the original source alpha.
Inputs are captured premultiplied RGB bytes, not reconstructed straight
color; translucent edges can therefore influence the model. The model
does not generate alpha. This is a color stylization, not a scalar map.
A saved compact RG8 preference is suppressed for this profile and
restored when returning to a scalar profile. Reduced staging remains
optional with its existing approximate alpha and interpolation policy.
The reusable contract permits 32–512 aligned32 canvases, but only
256×256 was qualified. NHWC preprocessing currently uses C++ even in
Rust-enabled builds; the existing Rust CHW path is retained.

IAT (profile 3) accepts the local low-light (LOL-v2) and exposure
correction exports. Select the appropriate weights explicitly; both
share the same graph contract. RGB CHW input is normalized to [0,1],
following the [upstream IAT demo](https://github.com/cuiziteng/Illumination-Adaptive-Transformer/blob/main/IAT_enhance/img_demo.py).
The one float32 `input` tensor and the three named float32 outputs
`mul`, `add`, and `enhanced` must all have dynamic
[-1,3,-1,-1] metadata. Output order is immaterial; reject missing,
duplicate, unexpected or wrongly shaped outputs. Request/bind only
`enhanced` by name and validate its concrete shape and finite values.
Intermediate maps may still be computed by the graph, but no separate
host tensor copies or presentation buffers are requested for them.
The result is three RGB unit-domain CHW channels, clamped, expanded
and premultiplied by source alpha using the color-image policy above.
Compact output is suppressed, and the default bounded 256×256 canvas
and optional reduced staging policies remain. Other sizes are unqualified.

The tested local IAT models use ONNX IR 10. ORT 1.17.1 rejected
them (maximum IR 9); use a compatible installed runtime, for example
the qualified ORT 1.23.2, in explicit CPU or CUDA mode. The C API 17
header requirement is unchanged. No graph conversion or automatic
provider fallback is attempted.

The direct mapped CUDA GL filter supports all four explicit profiles;
nonmatching model contracts are rejected. Each profile uses its own
channel order, layout, normalization and output interpretation.
All profiles require one input and rank-four float32 tensors;
IAT explicitly requires three named graph outputs, the others one.
Inference uses the selected output and the declared NCHW or NHWC
layout. Dynamic model output is validated against the selected concrete
dimensions at Run, or bound to explicitly sized CUDA tensors.
Tensor names/shapes cannot prove model provenance or training semantics;
the user must choose a trusted matching model.

Check Require CUDA provider to explicitly request CUDA; unchecked
means explicit CPU mode (two intra-op threads). Failed CUDA provider
initialization does not retry on CPU. A CUDA session may contain CPU
partitions; profile the graph to establish actual kernel placement.
No network/model download or cloud fallback. Model loading and all
ORT calls, including session release, run on the worker. Model/path, profile
or provider changes retire prior frames; loading or failed model
bypasses live video, never silently substitutes the demo. Clear the
model path to select the original demo. Change the model/profile/provider
selection to retry after an error. Session construction and Run can
allocate and block; shutdown joins the worker and therefore may wait
for an in-progress ORT operation. The 350 ms frame freshness policy
still applies; this is not a guaranteed real-time inference engine.

The runtime library mapping stays resident for process lifetime
(`RTLD_NODELETE`); individual sessions, tensors and environments
are released. This avoids the intermittent CUDA unload/reload crash
observed during qualification. Restart OBS to replace the selected
runtime library. No general coexistence guarantee with other ORT
versions or plugins is established.

The existing `starter_gpu_worker_v1` procedure additionally reports
`model_state` (0 demo, 1 loading, 2 CPU session ready, 3 CUDA session
ready, 4 error), `model_runs` and `model_errors`. Session readiness
does not prove completed or presented work; observe the existing
freshness and upload/draw fields.

For actual-model qualification, configure with `ENABLE_TESTS=ON` and
supply both `STARTER_TEST_ONNX_RUNTIME` and `STARTER_TEST_ONNX_MODEL`
(the PiDiNet model). `STARTER_TEST_ONNX_PROVIDER` defaults to `cpu`;
set it to `cuda` to qualify the CUDA path. CTest then
runs real model calls and compares normal OBS program output against
a separate execution of that model, including invalid-path live
bypass and reload. Without those paths, the native tests do not
qualify inference. The test executable `template-onnx-test` accepts
runtime path, model path, provider, and an optional profiling prefix
for actual ORT kernel placement inspection. No model or ORT binaries
are bundled or downloaded by the template.

For a second real model, also configure
`-DSTARTER_TEST_MODNET_MODEL=/absolute/path/to/modnet-fp32.onnx`.
This extends the existing PiDiNet qualification rather than replacing
it. Optionally generate an independent CPU oracle with a local Python
environment containing NumPy and ONNX Runtime:

```sh
python tests/modnet-reference.py /absolute/path/to/modnet-fp32.onnx /tmp/modnet-reference.rgba
# Additional CMake option:
# -DSTARTER_TEST_MODNET_REFERENCE=/tmp/modnet-reference.rgba
```

The patterned non-portrait fixture tests actual model response and
premultiplied output, not portrait segmentation quality. Native tests
exercise MODNet program pixels, reject a wrong or unknown profile,
and restore PiDiNet. For the AnimeGAN image-output qualification use
`STARTER_TEST_ANIMEGAN_MODEL` and optionally
`STARTER_TEST_ANIMEGAN_REFERENCE`, generated with
`python tests/animegan-reference.py /absolute/path/to/animegan-hayao.onnx /tmp/animegan-reference.rgba`.
The independent patterned test checks all RGB/alpha bytes; native tests
check actual program color output, compact-mode suppression, wrong-profile
live bypass and recovery to scalar compact presentation. Model-specific
usage terms must be checked independently; the template does not bundle,
download or redistribute any of the models.

For IAT qualification add `STARTER_TEST_IAT_MODEL` (LOL-v2)
and/or `STARTER_TEST_IAT_EXPOSURE_MODEL`, with their respective
optional `STARTER_TEST_IAT_REFERENCE` and
`STARTER_TEST_IAT_EXPOSURE_REFERENCE` RGBA oracles. Generate each
with `python tests/iat-reference.py /absolute/model.onnx /tmp/reference.rgba`.
The separate `tests/verify-iat-output-order.py` test accepts the
built template-onnx-test executable, runtime library, PiDiNet model,
IAT model and IAT oracle paths (in that order). With local Python
onnx installed and the loader path set, it creates temporary
variants of the real IAT graph, tests two output permutations and
rejects missing/unknown auxiliary outputs. The original graph is
not modified. These are numerical and native lifecycle tests,
not image-quality or sustained live-FPS benchmarks.

### Optional model-resolution staging

In the ONNX worker filter, **Reduce transfers at model resolution
(approximate alpha and interpolation)** is off by default. After a
local model is validated and ready, use its fixed input dimensions
for both staging and upload if neither dimension exceeds the source.
Do not upscale a small source just to stage it. The demo, exact
capture meter, direct CUDA GL filter and default full-resolution
model path retain their existing contracts.

The graphics lane captures upstream once at full source resolution,
then renders that texture into an independent reusable RGBA8 target
at model resolution using OBS's linear clamp sampler in byte space.
It stages only the smaller texture; mapped rows are copied into
owned CPU mailboxes before unmap. The worker processes model-sized
RGBA and the graphics lane uploads model-sized RGBA. The normal OBS
draw scales the result to the source dimensions. Both source and
sample geometry travel with the epoch/sequence/time tag. Source,
model or sampling-mode changes retire the prior texture and work.
The proc retains source dimensions in `width`/`height` and adds
`sample_width`/`sample_height` for the presented result. A failed
reduction bypasses using the live captured image, without rendering
upstream a second time.

This is an explicit quality/performance tradeoff: GPU bilinear
sampling can differ from CPU Q8 rounding, the output is interpolated
on display rather than nearest-neighbor expanded on CPU, and the
original full-resolution alpha detail is not reconstructed. Alpha is
preserved at the sampled resolution. It is not an area-filtered
downsampler, exact matte or zero-copy inference. Full-resolution
capture is still needed; capture/readback/upload can still stall.
Keep the default mode when exact original alpha or the existing
pixel reference is required.

For the tested 160x96 PiDiNet export, 1080p nominal packed RGBA
readback+upload falls from 16,588,800 to 122,880 bytes (135x less,
99.26% reduction), and the six CPU frame slots fit the smaller
geometry after warmup (0.35 MiB rather than 47.46 MiB). Driver row
pitch, GPU resources, tensor transfers and model storage are
additional. Real program-output tests compare this mode with an
independent model+linear presentation reference, exercise switch
back to full resolution and smaller-than-model sources, and verify
patterned RGBA downsampling and state restoration on actual OBS
graphics.

An explicit physical-GPU benchmark compares serialized full and
reduced stage/map/copy, C++ preprocessing, bound CUDA inference,
postprocessing and upload admission, with existing textures,
alternating samples and a warm median of 10. It excludes source
capture, production worker scheduling, final presentation and GPU
upload completion. Run with trusted local dependencies available
on the loader path:

```sh
tests/benchmark-reduced-staging.sh /path/to/obs-sdk \
  /path/to/ort-api17/include /path/to/libonnxruntime.so \
  /path/to/pidinet-160x96.onnx
```

Measured on OBS 32.2.0, RTX 2070 SUPER, Ryzen 7 7700, NVIDIA
OpenGL, CUDA 12.9/ORT 1.23.2 and the tested model:

| Source | Full | Reduced | Ratio |
|---|---:|---:|---:|
| 640x360 | 3.274 ms | 2.320 ms | 1.41x |
| 1920x1080 | 10.896 ms | 3.235 ms | 3.37x |

These are serialized probe measurements, not sustained live-filter
FPS, a Rust baseline, or a guarantee on other hardware.

### Optional compact grayscale + alpha transport

The ONNX worker filter also offers **Compact grayscale + alpha upload
(RG8)**, independently of reduced-resolution staging, off by default.
Each result stores its already premultiplied grayscale byte and its
alpha byte in an interleaved two-channel payload. For scalar-image profiles, the worker emits
these bytes directly, rather than generating a full RGBA image and
repacking it. The output mailbox fits the requested two-byte geometry;
the input remains RGBA. The format is carried with the source/sample
geometry and generation tag. Toggling it retires old results.

The graphics lane uploads into a dynamic GS_R8G8 texture, point-samples
it in byte space into a reusable RGBA8 texrender with
`effects/starter-edge-unpack.effect`, then uses the unchanged sRGB-aware
presentation path. This retains the exact premultiplied gray and alpha
bytes at the selected processing resolution; reduced staging still
has its previously documented sampling/alpha-detail tradeoff. Missing
shader, unsupported texture allocation or failed upload/expansion
bypasses live video, with the existing fault backoff. There is no
implicit conversion to an opaque edge map. Color-image profiles, the demo and direct CUDA GL filter retain
RGBA output. The proc's `output_bpp`
reports 2 or 4 for a fresh presented result, zero otherwise.

Nominal packed payloads, excluding driver padding and tensor copies:

| 1080p source / 160x96 model | Readback + upload | CPU frame slots after warmup |
|---|---:|---:|
| Full RGBA | 15.82 MiB | 47.46 MiB |
| Full RG8 output | 11.87 MiB | 35.60 MiB |
| Reduced RGBA | 120 KiB | 360 KiB |
| Reduced RG8 output | 90 KiB | 270 KiB |

Output payload and upload bytes are halved, combined frame transfer
bytes and CPU slot payload fall 25% at the same processing resolution.
The expansion target adds GPU storage and a draw pass, so this is not
necessarily a speed or GPU-memory improvement. The benchmark above
now rotates four variants (two warmup cycles, ten measured cycles
each) and includes RG8 expansion submission. In a local RTX 2070
SUPER run with the same model and private-stream CUDA binding:

| Source | Full RGBA | Full RG8 | Reduced RGBA | Reduced RG8 |
|---|---:|---:|---:|---:|
| 640x360 | 3.759 ms | 3.683 ms | 2.353 ms | 2.565 ms |
| 1920x1080 | 10.276 ms | 10.340 ms | 2.901 ms | 2.685 ms |

These are serialized probe medians, not completed GPU presentation,
sustained FPS or evidence of a consistent RG8 latency gain. Real
OpenGL tests expand 299 patterned pixels at odd row width with exact
gray/alpha parity, restore sRGB state, and exercise compact output
and format transitions with actual ONNX program output on OBS 32/33.
D3D and Metal compact graphics paths remain unqualified.

### Persistent CUDA tensors and direct OpenGL interoperability

In the optional ONNX edge mode, choose **Require CUDA provider** and
**Persistent CUDA tensors** to reuse fixed device-0 input/output tensors
and an ORT I/O binding for the session lifetime. This opt-in is distinct
from the original CUDA Run path; requiring binding without CUDA is an
error. It uses the local CUDA driver ABI dynamically, not a hard
libcuda/libcudart dependency or CUDA toolkit requirement for the plugin
build. ORT's CUDA allocator supplies the tensors; their memory location
and device ordinal are checked. The bound session owns a nonblocking device-0 primary-context CUDA
stream, supplied through the ORT API 17 V2 `user_compute_stream` option.
The option is checked before session creation; ordinary provider Run
synchronization is retained. The host-mediated path lazily allocates
pinned input/output tensor storage and reuses it, queues copies on that
stream, runs the bound session, and synchronizes before consuming the
downloaded edge tensor. For the 160x96 model this is 245,760 bytes of
pinned host tensor storage; direct mapped consumers allocate none. No silent alternate provider or
unbound fallback on failure. The existing CPU pixel handoff and OBS
texture upload are still used in the production filter. The additional
`model_bound` diagnostic indicates an initialized bound session, not
confirmed inference or presentation.

`OnnxEdge::device_input()`, `device_output()`, `model_width()`,
`model_height()`, `compute_stream()`, and `run_device()` allow a trusted device-side consumer
to prepare/read the session's tensors directly. These are borrowed
addresses, not shared ownership. One worker owns the session; the caller
must use device 0's primary CUDA context and either enqueue preparation
on the borrowed compute stream or explicitly synchronize an external
producer before inference. Do not access data during a run; retire
leases before destroying the session. The stream outlives all its ORT
objects. It must not be destroyed or shared with unrelated callers. CUDA readiness does not guarantee all graph
partitions run on CUDA.

The separately compiled `src/runtime/cuda-gl-edge.cuh`
provides actual OpenGL registration, mapping, profile-specific CUDA Q8
bilinear preprocessing into the bound input, inference, whole-tensor
finite-value validation, and scalar or RGB conversion into a mapped
output RGBA8 texture. It validates backend,
matching CUDA device, texture geometry/format, nonaliased resources and
mapped array extent. Alpha is preserved. No frame or tensor bytes are explicitly copied through host memory by
this bridge for the qualified graphs (ORT may execute CPU partitions); a four-byte
finite-output status is copied asynchronously to a persistent pinned host
flag and checked after compute-stream completion. GPU copies, driver synchronization
and mapping overhead are not ruled out.

Graphics lane owns registration/map/unmap and the underlying textures.
A persistent CUDA worker uses mapped arrays without acquiring the
OBS graphics context. Each graphics resource set owns a separate
nonblocking interop stream for map/unmap. The worker synchronizes
that stream before touching the mapped arrays, executes preparation,
bound inference and finishing on the session's compute stream,
and synchronizes that stream before publishing completion. The
graphics lane then unmaps using the original interop stream.
There are no explicit device/context-wide synchronization calls
in the starter's inference paths. Provider internals, allocation,
driver interop and teardown may still synchronize or stall.
Completion must be established before unmap; do
not draw, overwrite, resize or destroy mapped resources. On failure,
discard partial output and retire the job; fatal device/unmap failures
require quarantine rather than reuse. If stream completion cannot
be established, the production direct filter stops its worker,
quarantines the mapped resources, surfaces, session, flag and streams,
and bypasses until process restart. This intentionally retains one
uncertain resource set per poisoned instance. Actual fatal device
failure has not been injected. The direct filter below uses
this helper in a bounded non-waiting scheduler. No portable D3D/Metal
or cross-device path is implemented.

Run actual-model binding tests with `STARTER_TEST_CUDA_BINDING=ON`
and `STARTER_TEST_ONNX_PROVIDER=cuda` plus the existing explicit runtime
and model test paths. The ordinary CMake build does not compile CUDA
kernels. To compile and run the physical OpenGL qualification separately
with an existing CUDA toolkit, authenticated NVIDIA display and
matching runtime dependencies available to the process:

```sh
NVCC=/path/to/nvcc CUDA_GL_ARCH=sm_75 tests/verify-cuda-gl.sh \
  /path/to/obs-sdk /path/to/ort-api17/include \
  /path/to/libonnxruntime.so /path/to/pidinet-160x96.onnx
```

The probe renders real OBS textures, maps them, runs a persistent
worker outside the graphics context, unmaps, renders the result, and
compares actual readback with the host-mediated reference over changing
frames and multiple source geometries. Append a profile ID (0 PiDiNet,
1 MODNet, 2 AnimeGAN, 3 IAT) to the probe command with matching model
weights. The PiDiNet isolation check holds a
separate nonblocking stream pending while warmed host-mediated and
mapped inference complete, using a bounded callback gate. A temporary
negative control reintroducing a device-wide barrier is rejected.
An exploratory MODNet isolation test failed even though mapped pixels
matched. No cross-model stream independence claim is made; provider
operations may synchronize beyond the explicit private stream.
The benchmark compares serialized
stage/map/copy + C++ preprocessing/CUDA Run/postprocess + dynamic
upload submission against direct map/worker inference/unmap, excluding
capture and verification draw/readback. This is not live-filter FPS or
a comparison against the optional Rust preprocessing path. It can be
slower at small source resolutions; measure on the target backend.
No downloads, live OBS install or new default dependency.

On RTX 2070 SUPER with CUDA 12.9 / ORT 1.23.2, the extended
physical probe qualified all five local model files on OBS 32.2.0
and 33.0.3, seven changing premultiplied-alpha frames at each of
127x73, 160x96 and 1920x1080 (210 total). 189 frames were byte-exact,
21 had a maximum difference of one byte value. Direct sessions
allocated no pinned host tensor buffers. OBS 33 serialized warm
1080p medians (same C++ host-mediated CUDA reference; excludes
capture and validation draw/readback):

| Model | Host-mediated | Direct |
|---|---:|---:|
| PiDiNet | 9.076 ms | 4.374 ms |
| MODNet | 18.635 ms | 11.115 ms |
| AnimeGAN | 32.643 ms | 24.065 ms |
| IAT LOL-v2 | 25.310 ms | 16.315 ms |
| IAT Exposure | 25.590 ms | 18.375 ms |

Not an end-to-end FPS or general latency guarantee. Small-source
results were mixed. All mapped output remains RGBA, even for scalar
profiles, retaining source-resolution alpha. No new HDR, larger
canvas, alternate backend or model quality qualification.

### Direct CUDA/OpenGL model filter

For supported native Linux NVIDIA systems, the optional
**Starter CUDA GL Model Filter** (`<module>.cuda-gl-edge`) integrates
the direct texture bridge with a real OBS filter scheduler. It is a
separate opt-in source type, not an automatic change to the
CPU-mediated worker filter. Generate with `--feature gpu-worker-filter`
and configure the same explicit local ONNX SDK/runtime/model contract
described above, plus:

```sh
cmake -S . -B build -G Ninja \
  -Dlibobs_DIR=/path/to/obs-sdk/lib/cmake/libobs \
  -DSTARTER_ENABLE_ONNX_EDGE=ON \
  -DSTARTER_ONNX_INCLUDE_DIR=/path/to/ort-api17/include \
  -DSTARTER_ENABLE_CUDA_GL_EDGE=ON \
  -DCUDAToolkit_ROOT=/path/to/cuda \
  -DSTARTER_CUDA_GL_ARCH=sm_75
cmake --build build
```

Choose the actual GPU architecture (sm_75 is the tested RTX 2070
SUPER). CUDA toolkit/nvcc and its shared runtime are required only for
this build option; the CUDA runtime and ORT provider dependencies must
be resolvable by OBS at runtime. Set `STARTER_ONNX_RUNTIME` before
launching OBS, attach the filter, select a matching trusted local model
and profile (PiDiNet remains the default), and a processing rate from 0–10 samples/s. Empty path or zero
rate is live bypass. No automatic CPU or host-mediated fallback.

One capture texrender and two reusable output textures form a
bounded resource set (up to 23.73 MiB RGBA8 pixel capacity at 1080p,
excluding driver/model allocations). One in-flight lease holds the
capture and work texture; the other output may remain available for
drawing. The render callback polls completion and never waits on the
model worker. Capture is rate-limited; no queue grows under load.
Unmap completed work before promotion. A generation-tagged result
expires 350 ms after capture; resize, enable/detach, target and
model/profile/rate changes retire old work. Stale leases are reclaimed after
completion on render/tick or final destruction; resize does not
destroy mapped resources. Missing, stale, loading, failed or
unsupported output bypasses live video. Destruction joins the
worker before destroying graphics resources. CUDA map/unmap,
allocation, registration, synchronization and shutdown can still
block; no hard latency/cancellation or fence-free guarantee.
Fatal map/unmap/unregister or uncertain stream completion errors quarantine the bounded resource set
rather than reusing potentially mapped textures; restart OBS after a
poisoned driver state. This is a narrowly qualified local model
example, not universal neural inference or an A/V sync filter.

A failure to allocate or start the CUDA GL worker logs a module-scoped
error and returns null plugin data. The optional Linux native test probe
rejects one worker thread creation, checks the diagnostic and absence of
a registered runtime procedure on the failed instance, then confirms
that a fresh instance starts successfully. Fault injection is confined
to the CUDA-enabled test executable; the distributed module and minimal
probe do not contain it. This test does not simulate a CUDA driver fault.

Read `starter_cuda_gl_edge_v1` using a strong source reference.
It reports `available`, `busy`, `state` (0 empty, 1 loading,
3 ready, 4 error, 5 poisoned), `submitted`, `completed`, `presented`
(draw submissions), `retired`, `failures`, `sequence`, `width`, and
`height`. These independent observations are not display fences.

For hardware qualification, configure `ENABLE_TESTS=ON`,
`STARTER_TEST_ONNX_PROVIDER=cuda`, both actual-model test paths,
`STARTER_TEST_DIRECT_GL=ON`, and optionally
`STARTER_TEST_CUDA_BINDING=ON`. Run CTest on the actual NVIDIA display,
not Xvfb/llvmpipe. The direct filter tests exercise normal program-output
pixels, disable, retirement while mapped, resize and model reload.
Use the separate `verify-cuda-gl.sh` probe to compare changing texture
bytes and serialized transfer costs. Neither benchmark establishes
end-to-end FPS. Software GL and other unsupported devices must bypass;
Windows D3D, macOS Metal, multi-device, arbitrary model and fatal driver
recovery are not qualified.

### Asynchronous video processing archetype

Generate with `--feature async-video-filter` and attach **Starter Async
Video Filter** to an asynchronous video source. It performs adjustable
0–100% byte-domain desaturation of full-range SDR RGBA/BGRA frames,
preserving alpha, and native 8-bit SDR Y'CbCr in full or limited range.
Supported YUV formats are I420, NV12, I422, I444, YUY2, YVYU and UYVY.
For YUV, preserve encoded luma exactly and move each chroma byte toward
neutral 128 using integer rounding:
`(chroma * (100 - strength) + 128 * strength + 50) / 100`.
This avoids a conversion to/from RGB, preserves the declared range
and color matrix, and does not claim equality to the separate RGB
desaturation formula. No clipping of out-of-range codes, color-space
conversion, or chroma resampling is performed.

Zero strength, unsupported formats (including YUV with alpha and
higher bit depths), transfer other than DEFAULT/SRGB, deinterlacing,
invalid dimensions/plane pointers/stride or frames exceeding
the full-HD area/axis budget bypass immediately. Require even width/height for 4:2:0
and even width for 4:2:2. RGB still requires full range.
No model or Qt dependency.

The callback/worker lanes use two three-slot LatestMailbox instances
and one owned raw fallback buffer (seven geometry-fitted CPU buffers;
55.37 MiB maximum raw pixel capacity per instance, not total host
memory). Each slot has exact sequence, control revision, frame timestamp,
dimensions, strength and native format. Input, output and fallback
fit the sum of active plane rows, not padded host strides. For 1080p
I420/NV12 the seven warmed slots total 20.76 MiB, for 4:2:2 27.69 MiB,
and for I444 41.53 MiB (compared to 55.37 MiB RGBA). These are
requested CPU pixel payload bytes, not total RSS, and older slots
shrink when recycled. The worker processes the newest
input, and the callback accepts a result only for the exact prior frame.
At a missed deadline it outputs that prior frame's original pixels.
The output uses the prior input timestamp, not the newer frame's
timestamp, with matching color/alpha/format metadata. The first frame
is deferred: its host reference is released after copying the pixels.
The callback never retains a borrowed OBS frame pointer across ticks.
Subsequent compatible input buffers are used for delivery of the
previous exact image. Row padding is never overwritten.

This deliberately adds one input-frame delay in continuous supported
video; processing does not block waiting for the worker. A discontinuity
(backward/duplicate timestamp, >1 s timestamp jump, >=250 ms between
callback arrivals, metadata/size/format/control change, detach or enable
transition) retires pending data. A final deferred frame with no
successor is not drained. A flush invisible to the filter with otherwise
continuous timestamps can still deliver one prior owned frame; do not
claim atomic seek or renderer cuts. Do not use this simple policy
unchanged for long-latency inference, synchronized multistream pipelines,
GPU resources or interlaced input. Frame admission signals the waiting
worker; neither scheduling latency nor end-to-end A/V synchronization has
been benchmarked.

The instance proc `starter_async_video_filter_v1` returns integer
`queued`, `processed`, `fallback`, `bypassed` and `strength`.
Lifetime counters are independent observations of admitted inputs and
callback output decisions, not proof of presentation or worker latency.
The strength value reflects the applied control setting. Call from a
non-real-time consumer retaining a strong reference to the filter.
Missing proc means no provider.

Native tests consume exact timestamped RGBA/BGRA and all seven YUV
layouts through the actual attached filter, check full/limited range,
color metadata, changes in range, format, settings and cache, and
read back real OBS program pixels. Native tests compose both worker
archetypes as well. Portable tests force missed deadlines, reject
short plane arrays, null planes, odd subsampled dimensions and bad
strides, check padding and native allocated bytes, and verify
same-byte-size format transitions. Existing concurrent RGB production
and exact raw/processed output tests remain. Camera/decoder capture,
10-bit/HDR processing and end-to-end A/V timing are not qualified.

For a fast explicit local compatibility slice use
`OBS_TEMPLATE_MATRIX_FOCUS=async-video-filter python3 tests/test_feature_matrix.py`
with the selected SDK/loader environment. It checks baseline, the
selected feature alone, each pair involving it, all other features,
and all features. Pairwise is the default; set
`OBS_TEMPLATE_MATRIX_FOCUS=all` for exhaustive qualification.

### Asynchronous audio analysis archetype

Generate with `--feature audio-analysis`, attach **Starter Audio Analysis**
to an audio source, and use **Refresh analysis** in its properties to see
the latest aggregate linear sample RMS and sample peak. It does not change
samples, timing, gain, or monitoring. It does not need Qt, a network service
or an inference model. This is a block meter, not LUFS, true peak,
a continuous recording, or a meter synchronized to video.

The OBS audio callback copies a complete planar block into three
preallocated, ownership-separated mailbox slots (up to eight channels,
4096 frames per block, 384 KiB maximum raw float payload per instance).
An independent worker polls every 5 ms during active audio (50 ms
when disabled or after roughly 100 ms without work), measures the newest pending block,
and publishes a small coherent snapshot. Superseded blocks are discarded
only for analysis. Malformed, empty or oversized blocks are rejected
without affecting audio; no resize, allocation, worker lock, logging,
or notification is performed in the filter's steady-state callback.
Enable changes and shutdown wake it through the control lane; the first
block after idle may wait for the longer interval. This is not a measured
scheduling/latency guarantee.
The worker joins before the filter state is destroyed.

Other native plugins can call the instance's procedure while retaining
a strong reference to the exact filter source:

```c
calldata_t args = {0};
if (proc_handler_call(obs_source_get_proc_handler(filter),
                      "starter_audio_analysis_v1", &args) &&
    calldata_bool(&args, "available")) {
    double rms = calldata_float(&args, "rms");
    double peak = calldata_float(&args, "peak");
    /* Consume the coherent measurements. */
}
calldata_free(&args);
```

The versioned proc outputs `available` (bool), `sequence`, `frames`,
`channels`, `age_ms`, `invalid_samples`, `superseded`, `rejected`
(integers), `rms` and `peak` (float/double calldata). RMS is
sqrt(mean of squared finite samples across planes); peak is maximum
absolute finite sample. Non-finite samples are excluded and counted,
and an entirely non-finite block is unavailable. Values may exceed 1.0.
Age is monotonic time since capture; a result aged 500 ms or more is
unavailable with zeroed measurements. Disabled, detached or superseded
generation data is invalidated, and age -1 denotes no current reading.
Sequence advances per accepted block (gaps are expected); the superseded
and rejected lifetime counters are independent diagnostic observations.
Missing proc means absent provider. Do not call this proc on a real-time
audio thread or retain an OBS pointer without its lifetime reference.
The refresh button is on demand, not a live visualization.

The matrix uses actual OBS input -> attached filter -> capture callback,
then reads the real procedure and native properties. It verifies unchanged
stereo samples, RMS/peak, first-use, enable/disable, detach/reattach,
a 128-block burst ending at the newest result, and stale capture age.
The portable regression forces a blocked mailbox, non-finite samples,
oversized input and generation changes without depending on scheduler timing.
Audio-only tests do not require graphics initialization.

### Optional native desktop qualification

The Scene Inspector registers during module load, before OBS restores its
layout. It uses native widgets and the host Docks menu, never forces itself
open, and releases its callback and OBS-owned dock at frontend exit.
It is inert in a headless libobs host.

The Linux feature matrix builds 20 pairwise configurations by default (512 subsets when explicitly exhaustive), checks direct Qt and
frontend dependency isolation, runs a real Qt widget test for dock
configurations and exercises the installed libobs module. That matrix is
not by itself a complete desktop test. For a matching installed Debian-family
OBS desktop, explicitly run:

```sh
bash tests/verify-dock-host.sh /path/to/matching/obs-sdk
```

The separate test-only companion module checks fresh hidden state, actual
OBS Docks action, a real program-scene change, close/reopen, then open and
closed visibility across two restarts. The script requires Xvfb and
bubblewrap, uses an isolated profile, restricted bundled plugins,
software OpenGL and no network; it retains receipts and logs in its
printed temporary workspace. It fails on nonmatching SDK/desktop
versions, timeout or missing normal unload. This desktop test is not
automatically dispatched by the libobs-only shared CI environment.

### Managed package installation and rollback

Use the shared `obs-plugin-ci/scripts/install_package.py` installer.
See the engine's [managed Linux package deployment guide](https://github.com/myrqyry/obs-plugin-ci/blob/b3f51698af8ba4019a5f567d9565617abaa3ab71/README.md#managed-linux-package-deployment-local-opt-in)
for commands and supported targets. It consumes the verified binary archive and adjacent checksum,
defaults to a plan, requires explicit stopped-profile application and
maintains an owned-file manifest. It refuses unmanaged previous trees
rather than deleting unknown files, and retains rollback trees outside
the OBS plugin search directory. Rollback preserves user preset edits
made since the upgrade. Only Linux x86_64, OBS 32.2.0/33.0.3 are supported
by this installer. A successful byte transaction is not runtime
qualification; test the actual installed module with the matching SDK.
Never install the generic template into a live profile by default.

### Small reusable native runtime utilities

Generated projects inherit `src/runtime/` and the corresponding tests.
These are opt-in C++17 headers, not a mandatory thread pool or plugin
framework. Choose the ownership policy that matches the actual caller.

| Header | Contract |
|---|---|
| `spsc-ring.hpp` | SpscRing: fixed power-of-two usable capacity; DynamicSpscRing: construction-allocated power-of-two storage minus one slot. Single producer/consumer, drop new, consumer-only discard, reset while stopped |
| `planar-spsc.hpp` | Construction-allocated exact frame capacity per plane, one shared publication cursor; serialized producer and consumer, no allocation in queue operations |
| `audio-epoch.hpp` | Odd-active, nonzero even-paused, zero-disabled epoch; audio/worker acknowledgements after old-generation work, caller owns final validation |
| `realtime-snapshot.hpp` | Three pinned slots, one serialized publisher and concurrent readers; bounded attempts may skip publication or read; nonthrowing visit/read, conditional visit_if |
| `realtime-handoff.hpp` | Three-slot owning latest-wins handoff; publisher retires objects, consumer borrows until next consume without allocation or destruction |
| `latest-mailbox.hpp` | Three independently owned slots, one producer/consumer; supersede unread work, never overwrite an in-flight lease; optional preallocated payload factory and fallible private-slot fill |
| `leased-mailbox.hpp` | Multi-reader try-lock latest value; shared read leases can outlive mailbox, no reuse while published or leased; not hard real-time |
| `weighted-handoff.hpp` | Try-lock producer, single blocking consumer, drop oldest queued items on count/weight overflow; generation reset and close; in-flight item outside budget |
| `frame-geometry.hpp` | Each axis at most 1920, total area at most 1920 × 1080; portrait supported |
| `native-video-layout.hpp` | Bounded SDR RGB/YUV active plane layout, stride validation, owned row copy and direct chroma desaturation |
| `frame-storage.hpp` | Bounded lazy pixel allocation on the owning lane; resize only private slots, fail without publishing invalid bytes |
| `worker-wake.hpp` | libobs-backed coalesced semaphore wake for video/control workers; no callback mutex, may enter the OS, stop/join before destruction |
| `asset-worker.hpp` | Bounded latest-wins CPU asset decoding slots with generation retirement and joined shutdown |
| `worker-state.hpp` | Generation token, worker-owned monotonic progress, bounded 250/500/1000 ms retry admissions |
| `posix-child.hpp` | Exclusive adopted direct child or dedicated process group; worker/control-only nonblocking reap and bounded stop; no competing reaper |
| `weak-audio-tap.hpp` | Weak source capture; callback context survives until detach succeeds, expiry alone is insufficient |
| `perceptual-color.hpp` | Dependency-free SDR sRGB/OKLab/OKLCH gamut fitting, interpolation and color operations |
| `graphics-scope.hpp` | Scoped explicit context entry, blend-state restoration and framebuffer sRGB restoration; guards do not acquire context implicitly in render |

Do not use lossy snapshots for mandatory settings delivery; a scalar or
packed atomic can be simpler. Generation equality alone is not a commit
lock: revalidate at a serialized final commit or carry the token to the
consumer. The mailbox is for CPU payloads with synchronous leases, not
a general GPU fence or multi-consumer frame pool. Stop and join all lanes
before destroying/reconfiguring whole mailbox storage. Private CPU slots
can change allocation only on their current owner lane. The headers do not start
workers or impose a scheduler; the caller owns cancellation, waits,
thread lifetime and the cost of its fill/visit callbacks.

For periodic audio input with block period T and an initially empty queue,
a half-open worker pause of length P requires at least ceil(P/T) block
slots under ideal arrival timing; add existing backlog and jitter margin.
Round up to the ring's power-of-two capacity and measure catch-up and
latency independently. A full ring does not make an overloaded pipeline
stable. A three-slot 1080p RGBA8 mailbox costs about 23.73 MiB of raw
payload, excluding staging, textures and overhead.

For the capture, rendered worker and async video filters, pixel storage
starts empty. Each private slot fits the active packed byte count for
its format on first use or size change, then reuses it until that size
changes again.
Resizing cannot touch a slot leased by the other lane; older large
slots shrink only when recycled. First use and changing geometry
can allocate on a video/graphics callback and may stall; do not use
this policy for hard real-time audio. Applications with stringent
video deadlines may instead prewarm bounded storage off-callback.
Allocation failure rejects the input or invalidates the result
rather than publishing partial pixels; the async filter retains
its exact prior-frame raw fallback when output allocation fails.
No automatic 4K support: each axis caps at 1920 and area at 2,073,600 pixels.
Landscape 1920×1080 and portrait 1080×1920 consume identical payload memory.

Measured requested CPU pixel payload after slot warmup (not RSS,
allocator overhead, OBS cache, textures or model memory):

| Geometry | Capture meter (3 slots) | Worker filter (6 slots) | Async filter (7 slots) |
|---|---:|---:|---:|
| Before first frame | 0 | 0 | 0 |
| 320×180 | 0.66 MiB | 1.32 MiB | 1.54 MiB |
| 640×360 | 2.64 MiB | 5.27 MiB | 6.15 MiB |
| 1920×1080 | 23.73 MiB | 47.46 MiB | 55.37 MiB |

The shared Linux caller enforces a minimum of five CTests. The current
baseline Linux configuration registers six, including `posix-child`. `runtime-primitives` covers ordered
concurrent handoff, blocked reader/overflow, coherent snapshots, superseded
frames, generation and monotonic recovery. `runtime-obs-audio` uses a real
libobs audio source capture callback to copy planar stereo samples into
an owned queue, process them on a worker, reject a retired epoch, expose
a coherent snapshot/latest result, and join before shutdown.
The audio fixture is test-only; it does not add a production feature.
Existing real video pixel tests exercise the graphics guards.
For separate opt-in ASan/UBSan and TSan diagnostics use
`obs-plugin-ci/scripts/sanitized_ctest.py` with the matching SDK and
`--minimum-tests 5`. Passing diagnostics are not a formal concurrency
proof, real-time deadline guarantee, or instrumentation of libobs itself.

### Legacy dependency cache integrity

The upstream OBS 31 dependency path is retained for compatibility, with
SHA-256 verification of both downloaded and cached compressed archives.
If the resolver rejects a corrupt archive or an unowned/mismatched
extraction, move the named suspect item aside after inspection; it will
not delete or overwrite an existing dependency tree automatically.
Use a trusted dependency directory and avoid external writes during
configure. The extraction marker binds the original archive pin and
version, not every later mutation of a local SDK or source checkout.
Prefer the shared engine's verified installed-SDK receipt where possible.
Run `python3 tests/test_dependency_cache.py` for local cache regressions.
