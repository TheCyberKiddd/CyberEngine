# cyber_gameplay — module contract

**Domain:** runtime
**Kind:** framework
**Layer:** 10
**Order:** 150
**Status:** planned
**Milestone:** M6 — Playable runtime
**Owner:** @TheCyberKiddd

## Purpose

Gameplay framework: game rules and state, players and controllers, possessable characters, cameras, gameplay tags, and save games.

## Public API

`include/cyber/gameplay/`, namespace `cyber::gameplay`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_reflection`, `cyber_serialization`, `cyber_resource`, `cyber_input`, `cyber_world`, `cyber_physics`, `cyber_animation`, `cyber_audio`, `cyber_network`, `cyber_widgets`, `cyber_ai`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`

Forbidden: `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Framework classes are optional building blocks; a game can replace any of them.
- Everything replicable is designed for server authority from the start.
- Save data is versioned through cyber_serialization.

## Non-goals

- Genre-specific systems.
- Online services.

## Tests

Possession, controller lifetimes, save/load round trips, and replicated gameplay fixtures.

## Budgets

Framework overhead per player recorded.
