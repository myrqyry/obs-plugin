---
name: obs-starter-maintenance
description: Use in obs-plugin when changing the project generator, starter archetypes, metadata schema, inherited skills, CMake defaults, or migrating upstream template infrastructure. Not for fleet runtime pin updates (obs-runtime-pinning) or implementing a feature in a generated plugin.
---

# Maintain the OBS starter

Goal: deliver a usable generated project, not just a modified template.
Read root AGENTS.md, ACTIVE_WORK.md, and the relevant part of
docs/ENGINEERING_GUIDE.md (paths are relative to the repository root).

1. Identify the requested outcome and whether it belongs here, in an
   existing plugin, or in obs-plugin-ci. Inspect scripts/init-plugin.py,
   buildspec.json, CMakeLists.txt, tests/test_init.py, and affected helpers.
   Record the existing target/version/feature contracts before changing them.
2. Preserve the original platform build path until its replacement is
   qualified. Prefer the shared engine for SDK, package and audit mechanics.
   Do not add a second infrastructure engine or migrate existing plugins
   just because the starter changes.
3. Write a failing test at the generator or caller entry point. Test
   invalid names/metadata, existing destination preservation, tracked-file
   selection, and consistent identities across CMake, locale and workflow.
   Validate with scripts/validate-buildspec.cmake, use the schema feature
   registry, and test failure/concurrent destination publication.
   Extend only the relevant contracts. Keep template-only maintenance
   state and local provenance out of generated projects.
4. For a selectable archetype, specify actual registered source/filter/dock
   behavior, required SDK features and lifecycle. Generate into a disposable
   directory outside the source checkout; build and exercise the real
   registration/callback. Never label an empty registration or placeholder
   as a complete archetype.
5. Use the obs-plugin-qualification skill for package changes. Run
   python3 tests/test_init.py and python3 tests/test_source_package.py
   (matching SDK if necessary), then the native tests from README.md.
   For changes to inheritance, initialize Git in the disposable generated
   project and repeat its own generator test; confirm portable skill files
   and AGENTS.md routing remain usable.
6. Inspect working-tree and staged diffs, preserve unrelated edits, and
   update ACTIVE_WORK.md with meaningful evidence and gaps. Where local
   commits are authorized (including the established repository/user
   checkpoint policy), stage only this task's reviewed changes. Inspect
   the exact commit contents; exclude pre-existing unrelated staged hunks
   without resetting or unstaging another contributor's work. If a focused
   commit cannot safely be isolated, leave changes intact and report why.
   A local checkpoint is not permission to push or publish.

Completion: generated-project identity, behavior and test results are
verified; affected platform paths are either verified or explicitly
unqualified. No automatic push, release, live installation or cross-repo
migration is authorized by this skill.
