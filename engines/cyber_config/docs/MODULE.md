# cyber_config — module contract

**Domain:** runtime
**Kind:** service
**Layer:** 5
**Order:** 101
**Status:** planned
**Milestone:** M2 — Engine services
**Owner:** @TheCyberKiddd

## Purpose

Layered configuration (base, platform, project, user, command line) and console variables with typed values, change callbacks, access flags, and cheat/shipping restrictions.

## Public API

`include/cyber/config/`, namespace `cyber::config`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: None

Photon Renderer: `cyber_core`, `cyber_memory`, `cyber_platform`

Forbidden: `cyber_world`, `cyber_runtime`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Every resolved value can report the layer it came from.
- Console variables are registered once, by their owning module, with a type and a description.
- Reading a console variable on a hot path is lock-free.
- Shipping builds reject variables flagged as cheats or development-only.

## Non-goals

- The console UI (cyber_widgets and the editor).
- Renderer settings storage; Photon settings are bound through cyber_render_bridge.

## Tests

Layer precedence, command-line overrides, type coercion errors, change callbacks, thread-safe reads, and shipping restrictions.

## Budgets

Hot-path console-variable read is a single atomic load.
