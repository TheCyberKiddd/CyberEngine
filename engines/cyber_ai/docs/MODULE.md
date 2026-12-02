# cyber_ai — module contract

**Domain:** runtime
**Kind:** simulation
**Layer:** 9
**Order:** 140
**Status:** planned
**Milestone:** M7 — Production
**Owner:** @TheCyberKiddd

## Purpose

AI engine: behaviour trees, blackboards, perception, and environment queries.

## Public API

`include/cyber/ai/`, namespace `cyber::ai`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_reflection`, `cyber_resource`, `cyber_world`, `cyber_navigation`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_perf`, `cyber_jobs`

Forbidden: `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- AI decisions are time-sliced and budgeted per frame.
- Behaviour assets are data; no per-agent code generation.

## Non-goals

- Machine-learning inference in the first release.

## Tests

Behaviour tree execution fixtures, perception events, and budget enforcement under agent stress.

## Budgets

AI budget per frame enforced and reported.
