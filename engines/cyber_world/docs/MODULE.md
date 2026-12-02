# cyber_world — module contract

**Domain:** runtime
**Kind:** simulation
**Layer:** 7
**Order:** 120
**Status:** planned
**Milestone:** M3 — Content and world
**Owner:** @TheCyberKiddd

## Purpose

World engine: entity-component storage, systems and tick groups, transform hierarchy, levels, and spatially partitioned world streaming.

## Public API

`include/cyber/world/`, namespace `cyber::world`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_reflection`, `cyber_serialization`, `cyber_resource`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_perf`, `cyber_jobs`

Forbidden: `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Components are reflected data; behaviour lives in systems.
- System execution order is declared and validated, never implied by registration order.
- Multiple worlds can exist in one process (game, editor, preview).
- Structural changes are deferred to defined sync points.

## Non-goals

- Physics, animation, audio and other simulation (their sub-engines register components and systems).
- Renderer-side scene proxies (Photon cyber_scene, fed by cyber_render_bridge).

## Tests

Entity lifetime, query correctness, tick ordering validation, parallel system scheduling, and streaming in/out without leaks.

## Budgets

One million entities iterate a single-component query under 2 ms on the reference machine.
