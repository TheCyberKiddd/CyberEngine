# cyber_runtime — module contract

**Domain:** runtime
**Kind:** framework
**Layer:** 11
**Order:** 160
**Status:** planned
**Milestone:** M6 — Playable runtime
**Owner:** @TheCyberKiddd

## Purpose

The engine itself: start-up and shutdown ordering of every sub-engine, the main loop and frame pipeline, fixed and variable time steps, the game-to-render thread hand-off, and application lifecycle (focus, suspend, resume).

## Public API

`include/cyber/runtime/`, namespace `cyber::runtime`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_crash`, `cyber_config`, `cyber_localization`, `cyber_vfs`, `cyber_reflection`, `cyber_serialization`, `cyber_input`, `cyber_resource`, `cyber_world`, `cyber_physics`, `cyber_animation`, `cyber_audio`, `cyber_navigation`, `cyber_network`, `cyber_scripting`, `cyber_widgets`, `cyber_ai`, `cyber_render_bridge`, `cyber_gameplay`

Photon Renderer: `cyber_core`, `cyber_memory`, `cyber_platform`, `cyber_perf`, `cyber_jobs`

Forbidden: None

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Sub-engines start in dependency order and stop in exact reverse order.
- A sub-engine that fails to start stops the ones already started and reports why.
- The crash engine is the first service started and the last stopped.
- Single-threaded mode is permanent and is the debugging reference.

## Non-goals

- Game-specific logic (games and cyber_gameplay).
- Editor-only loop behaviour (editor/cyber_editor drives this module).

## Tests

Start-up/shutdown ordering, failure unwinding, frame pacing, suspend/resume, and headless server mode.

## Budgets

Engine overhead per frame with an empty world under 0.5 ms.
