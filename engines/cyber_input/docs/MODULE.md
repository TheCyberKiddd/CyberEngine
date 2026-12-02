# cyber_input — module contract

**Domain:** runtime
**Kind:** service
**Layer:** 5
**Order:** 107
**Status:** planned
**Milestone:** M2 — Engine services
**Owner:** @TheCyberKiddd

## Purpose

Input engine: keyboard, mouse, gamepad and touch devices, action and axis mapping, input contexts with priorities, rebinding, and force feedback.

## Public API

`include/cyber/input/`, namespace `cyber::input`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_application`, `cyber_config`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_platform`

Forbidden: `cyber_world`, `cyber_runtime`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Gameplay reads actions, never raw device keys.
- Input is sampled once per frame and is immutable for the rest of that frame.
- Device connect and disconnect are events, never errors.

## Non-goals

- OS windows and the raw event pump (cyber_application).
- UI focus and widget routing (cyber_widgets).

## Tests

Mapping resolution, context priority, rebinding persistence, hot-plug simulation, and replayed input determinism.

## Budgets

Input sampling under 0.1 ms per frame.
