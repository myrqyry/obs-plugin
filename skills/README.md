# Native OBS project skills

These repository-local skills are short task procedures, not replacement SDK
documentation. Start with AGENTS.md, select the narrowest applicable skill
below, and open only the relevant source and guide sections. Paths in each
skill are relative to the repository root. If a host does not automatically
discover this directory, open the indicated SKILL.md explicitly.

| Skill | Select when |
| --- | --- |
| [obs-module-lifecycle](obs-module-lifecycle/SKILL.md) | Source registration, settings, module compatibility/load, reference and callback lifetime |
| [obs-gpu-filter](obs-gpu-filter/SKILL.md) | Native effect or texture passes, parameter binding, visual response |
| [obs-realtime-worker](obs-realtime-worker/SKILL.md) | DSP, inference, codec/media, queue pressure, recovery and asynchronous processing |
| [obs-native-dock](obs-native-dock/SKILL.md) | Native Qt widgets, frontend actions, layout, palette, popup focus or visibility |
| [obs-visual-showcase](obs-visual-showcase/SKILL.md) | Real effect galleries, animated previews, native UI screenshots and documentation visuals |
| [obs-optional-interop](obs-optional-interop/SKILL.md) | Optional cross-plugin actions/snapshots or consented browser/native bridge |
| [obs-plugin-qualification](obs-plugin-qualification/SKILL.md) | Build, SDK, CI, installer, package or installed-artifact evidence |

Select a second skill only when work crosses its boundary. For example,
fixing a shader parameter selects GPU filter first, then qualification
when staging the changed binary. A theme file edit or browser overlay
belongs to its respective specialist, not the native dock skill.

The companion engineering guide in docs/ENGINEERING_GUIDE.md explains the
technical mechanisms; the selected skill defines the procedure and evidence
required. Read live matching SDK headers and caller contracts when versions
differ. A documented recipe does not authorize publishing or installing
anything.

<!-- starter-only:begin -->
## Template maintenance

Use [obs-starter-maintenance](obs-starter-maintenance/SKILL.md) for the
generator, inherited guidance, archetypes and template infrastructure.
This skill and this section are not inherited by generated plugins.

The template's docs/PATTERN_SOURCES.md records Meristem and plugin lineage.
<!-- starter-only:end -->
