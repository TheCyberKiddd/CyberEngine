# cyber_navigation — module contract

**Domain:** runtime
**Kind:** simulation
**Layer:** 8
**Order:** 133
**Status:** planned
**Milestone:** M7 — Production
**Owner:** @TheCyberKiddd

## Purpose

Navigation engine: navigation mesh generation and tiling, runtime rebuild, path queries, and crowd avoidance.

## Public API

`include/cyber/navigation/`, namespace `cyber::navigation`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_resource`, `cyber_world`, `cyber_physics`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_perf`, `cyber_jobs`

Forbidden: `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Path queries are asynchronous and bounded in time per frame.
- Tiles rebuild incrementally; a local change never rebuilds the whole mesh.

## Non-goals

- Decision making (cyber_ai).

## Tests

Generation golden meshes, path optimality on fixtures, incremental rebuild, and crowd stress tests.

## Budgets

Path query budget per frame enforced and reported.
