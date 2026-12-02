# cyber_animation — module contract

**Domain:** runtime
**Kind:** simulation
**Layer:** 8
**Order:** 131
**Status:** planned
**Milestone:** M5 — Simulation
**Owner:** @TheCyberKiddd

## Purpose

Animation engine: skeletons, clip sampling and compression, blend trees, state machines, IK, root motion, and animation events.

## Public API

`include/cyber/animation/`, namespace `cyber::animation`.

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

- Pose evaluation is data-parallel and allocation-free per frame.
- Skinning matrices are produced for the renderer; skinning itself is Photon's job.
- Animation graphs are assets, not code.

## Non-goals

- GPU skinning (Photon).
- Physics-driven ragdoll beyond the hand-off interface to cyber_physics.

## Tests

Sampling accuracy against reference poses, blend correctness, state-machine transitions, and compression error bounds.

## Budgets

Per-character evaluation cost recorded in tests/benchmarks.
