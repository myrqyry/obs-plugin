---
name: obs-realtime-worker
description: Use when adding or changing audio DSP, inference, media decoding, subprocesses, asynchronous worker handoff, queue overflow, latency or recovery in a native OBS plugin. For GPU draw ownership or Qt widget lifetime use their dedicated skills.
---

# Real-time and worker boundaries

Read the relevant Audio, workers and clocks section of
docs/ENGINEERING_GUIDE.md, current callback and worker code, and SDK
buffer lifetime contract. Determine the actual producer, consumer and
mutation owner rather than assuming all OBS callbacks share a thread.

1. Describe payload, capacity, latency policy, generation/seek epoch,
   ownership and shutdown order. Keep I/O, codec/model loading and
   unbounded waits off real-time callbacks. Allocate working buffers
   outside steady-state work when feasible.
2. Inspect src/runtime/ for the matching portable primitive and its tests;
   keep scalar atomics where sufficient. Choose the handoff by semantics: SPSC samples drop new data and retain
   exclusive head/tail ownership; a safely protected live packet queue may
   drop old packets and bound both bytes and time; latest-result mailboxes
   may discard stale frames; small diagnostics may skip a publication.
   Do not substitute one policy for another without consumer evidence.
   For video slots, separate writing, published and reader-leased
   ownership. Resize/stop must retire or drain leases before freeing them.
   Do not treat triple buffering or a mutex-protected index alone as proof.
3. Keep controls and result generations coherent; reject obsolete outputs
   after seek/model/config changes. Reset an SPSC queue only with both lanes
   stopped. Deliver cross-source work outside decoder/queue locks.
4. Use monotonic deadlines and bounded retry/cancellation. Expose actual
   provider and fresh work status, not just initialization. Only healthy
   work replenishes recovery budget; a decoder clock stall is not network
   loss. Never silently replace a requested local backend with cloud work.
   Distinguish no-progress startup from a previously advancing clock stall;
   only count continuous fresh observations while advancement is expected.
   A wake without an updated cancel predicate is not a stop mechanism.
5. Force a blocked consumer, overflow, reset, stale result, failure/retry
   and shutdown in focused tests. Run runtime-primitives and
   runtime-obs-audio CTests as appropriate, then the real consumer path. For DSP use measurable signals and
   finite/bypass/latency checks; for neural/media exercise the real selected
   model/codec/host callback, not a fixture masquerading as inference.

Completion: queue policy, real processing, and teardown are observed;
latency/performance claims state device, sample rate or workload, backend
and measured results. No blanket lock-free or cross-platform claim.
