# cyber_audio — module contract

**Domain:** runtime
**Kind:** simulation
**Layer:** 8
**Order:** 132
**Status:** planned
**Milestone:** M5 — Simulation
**Owner:** @TheCyberKiddd

## Purpose

Audio engine: device output, mixer graph, voices and virtualization, streaming, 3D spatialization, buses, and DSP effects.

## Public API

`include/cyber/audio/`, namespace `cyber::audio`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_config`, `cyber_resource`, `cyber_world`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_platform`, `cyber_perf`, `cyber_jobs`

Forbidden: `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- The audio thread never allocates, locks, or waits on the game thread.
- Device loss and device change are recovered without restarting the engine.
- Voice count is bounded; excess voices are virtualized, never dropped silently.

## Non-goals

- Middleware integration in the first release.
- Voice chat transport (cyber_network).

## Tests

Mixer correctness against reference buffers, underrun detection, device hot-swap, and spatialization accuracy.

## Budgets

Mixer cost under 1 ms per 10 ms block at the reference voice count.
