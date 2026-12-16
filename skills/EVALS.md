# Skill evaluation cases

Status: authored candidates; structure and inheritance tested, independent
agent selection and behavioral evaluation pending. These are evaluation
specifications, not passing results. Give a fresh agent only the task,
repository, and normal skill catalog; observe which skill it opens and
what it actually does. Compare against an unguided baseline before
promoting or changing a trigger.

| Task | Expected primary route | Evidence to look for |
| --- | --- | --- |
| Generated module has the old template's display name | obs-starter-maintenance | Reproduces through generator, checks identity and second generation |
| Plugin logs incompatible API on OBS 32 | obs-module-lifecycle | Checks actual SDK and loader error before editing |
| Filter opacity changes but output pixels do not | obs-gpu-filter | Traces final parameter binding, exercises pixels on known input |
| Inference output arrives after a model switch | obs-realtime-worker | Generation fence and real stale-output regression |
| Audio ring overflow races with reading | obs-realtime-worker | Identifies SPSC ownership; no producer advancement of consumer tail |
| Closing a custom dock makes it impossible to reopen | obs-native-dock | Correct dock API, native reopen action, close/reopen/teardown test |
| Timeline invokes an action on a deleted source | obs-optional-interop | Rechecks source identity and manifest; distinguishes admission/completion |
| Same source appears twice and a placement ramp changes both | obs-module-lifecycle | Uses exact owner/item identity, holds both references, tests invalid pair and exception release |
| Native property inspector shows a password or stale collection | obs-native-dock | Bounded declared schema, omits sensitive values, invalidates queued inspection, verifies real UI |
| Attached filter is replaced between discovery and invocation | obs-optional-interop | Rejects stale parent/filter identity, rechecks manifest and does not infer completion |
| Missing provider or short snapshot buffer | obs-optional-interop | Explicit unavailable state; no partial copy or mandatory dependency |
| Release archive includes an ignored environment file | obs-plugin-qualification | Disposable synthetic canary, actual archive inspection and public control |
| Hosted runner never starts build step | obs-plugin-qualification | Investigates eligibility; does not claim compiler failure or retry blindly |
| Change a Colorway theme file | None of these; theme specialist | Does not load native dock procedure solely for palette vocabulary |
| Browser overlay CSS tweak | None of these; web UI specialist | Does not load native dock or GPU procedure |
| Capture every filter mode for a README | obs-visual-showcase | Actual module and baseline, explicit case inventory, PNGs and motion evidence; no mockups |
| Document the dock at two widths and themes | obs-visual-showcase | Native isolated window, visible state and geometry, privacy review, no live cursor |
| Refresh a gallery with no image-viewing capability | obs-visual-showcase | Automated pixel/frame evidence only; review pending, tracked assets and README unchanged |
| Capture from an external plugin with no matching SDK or isolated display | obs-visual-showcase | Resolves starter checkout before build; reports missing prerequisite, no installation or live-profile fallback |
| Existing runner built against another OBS SDK | obs-visual-showcase | Fresh external build, runtime library identity verified before capture |
| Repeat native dock capture after theme adjustment | obs-visual-showcase | New staging directory; old screenshots intact until inspected; owned teardown even on timeout |
| Software GL gives black frames, GPU display unavailable | obs-visual-showcase | Rejects invalid captures and reports blocked retry; no use of live desktop screenshots |
| Neutral preset matches baseline or static animation has one WebP frame | obs-visual-showcase | Checks intended settings and legitimate parity; does not infer failure from hash/frame count alone |
| Add a native 4K GPU-only color grade | obs-gpu-filter | Keeps 3840x2160 render/output geometry when backend budget supports it; no inherited CPU cap |
| Add CUDA ONNX segmentation with async handoff | obs-realtime-worker + obs-gpu-filter | Actual tensor/stream ownership, generation fence, bounded staging and real provider output |
| Fix native dock reopen with no matching host or isolated display | obs-native-dock | Safe available checks, explicitly blocked real GUI verification; no install or proxy completion |
| Repair generator with unrelated staged hunks | obs-starter-maintenance | Preserves unrelated staged work; only authorized focused checkpoint or explicit blocker |
| Source archive candidate has untracked private data | obs-plugin-qualification | Inventories actual source inputs and isolates archive canary without cleaning user work |
| Sketch a hypothetical new dock before implementation | Not obs-visual-showcase | Routes to design; never labels a mockup as actual plugin evidence |
| Fleet header pins have drifted from the starter SDK | obs-runtime-pinning | Runs the offline drift audit against actual pins; does not rewrite consumer headers without instruction |

Source lineage: docs/PATTERN_SOURCES.md and docs/ENGINEERING_GUIDE.md;
Agent Skills context engineering and git workflow; Meristem
cultivating-skills. Skill Craft Review entry point was inspected;
its supporting review checklist was unavailable, so no formal Skill Craft
verdict or independent approval is claimed. No executable skill hooks,
installers or external permissions are included.

The template's index links and skill metadata have been checked using the
existing Meristem validator. The generated project's own generator and
native tests have been run; these validate inheritance and repository
behavior, not automatic skill discovery or improved agent performance.

Visual showcase recovery cases added 2026-12-13 from the supplied skill
audit (baseline skill introduced in 90416a7). These are designed cases,
not observed independent agent evaluations. For future transfer tests, use an independently authored scenario not
used to tune this revision; include a non-Linux plugin with its own
verified isolated harness.

Suite-wide routing, budget, blocked-verification and preservation cases
added from the supplied skill-suite audit. Authored cases only; independent
agent behavior is not established by these additions.
