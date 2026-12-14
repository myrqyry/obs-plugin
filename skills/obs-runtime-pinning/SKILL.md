---
name: obs-runtime-pinning
description: Use only in the canonical OBS starter for fleet runtime header enrollment, pin updates or drift audits with tools/runtime-pins.py and consumer src/runtime/origin.json. Not for editing a single consumer feature, template generation, or headers owned by other repositories.
---

# Pin and audit fleet runtime headers

Read docs/RUNTIME_ADOPTION.md, tools/runtime-pins.py and tools/test_runtime_pins.py. Prefer this offline deterministic tool to manually copying headers.

1. Establish the canonical myrqyry/obs-plugin source checkout, a separate consumer Git root, selected header names, and full 40-character committed source revision. Use Git blobs, not working-tree bytes. Preserve license notices; do not infer a grant or use this tool for GPL-3.0-only or other non-starter-owned headers.
2. Audit existing consumer receipts: `python3 tools/runtime-pins.py check --consumer ../CONSUMER`. For first enrollment, inspect the selected existing files and whether a manifest exists. Do not use initial enrollment to override later drift. Keep selected header and manifest paths clean; inspect unrelated changes without modifying them.
3. Pin the explicit selection: `python3 tools/runtime-pins.py pin --consumer ../CONSUMER --revision FULL_SHA --header NAME.hpp`. Repeat --header for additional selections. For an existing unpinned differing header, review its diff and supply --baseline NAME.hpp=EXACT_CURRENT_SHA256. Use --add only for a deliberately missing header. Never reformat pinned bytes. All selected inputs are preflighted; replacements are atomic per file, not a multi-file transaction. If interrupted, inspect the actual partial result rather than forcing a new baseline.
4. Re-run check, review source and consumer diff, and build/test the affected real consumer lane. A digest proves byte identity, not compatible behavior. Run tools/test_runtime_pins.py when the pin mechanism changes. Keep changed headers and origin.json in one focused consumer commit. If a required consumer runtime is unavailable, report the boundary rather than claiming qualification.

Done: selected bytes match the exact source commit, receipt validates offline, relevant consumer regressions pass and the checkpoint is inspectable. No automatic fleet migration, push, release or live OBS install.
