# cyber_physics — module contract

**Domain:** runtime
**Kind:** simulation
**Layer:** 8
**Order:** 130
**Status:** planned
**Milestone:** M5 — Simulation
**Owner:** @TheCyberKiddd

## Purpose

Physics engine: rigid bodies, colliders, scene queries, constraints, character movement, and fixed-step simulation behind a backend interface.

## Public API

`include/cyber/physics/`, namespace `cyber::physics`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_resource`, `cyber_world`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_perf`, `cyber_jobs`

Forbidden: `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Simulation runs at a fixed step decoupled from frame rate.
- Results are deterministic for identical inputs on the same platform and build.
- No backend type appears in a public header.

## Non-goals

- Destruction and cloth in the first release.
- Navigation mesh generation (cyber_navigation).

## Tests

Stacking stability, query correctness, determinism replays, and backend conformance suite.

## Budgets

Simulation step time recorded per scene in tests/benchmarks.
