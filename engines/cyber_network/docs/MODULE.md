# cyber_network — module contract

**Domain:** runtime
**Kind:** simulation
**Layer:** 8
**Order:** 134
**Status:** planned
**Milestone:** M7 — Production
**Owner:** @TheCyberKiddd

## Purpose

Network engine: transport, connections, reliability, reflected-property replication, remote procedure calls, relevancy, and client prediction support.

## Public API

`include/cyber/network/`, namespace `cyber::network`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_config`, `cyber_reflection`, `cyber_serialization`, `cyber_world`

Photon Renderer: `cyber_core`, `cyber_memory`, `cyber_platform`, `cyber_perf`, `cyber_jobs`

Forbidden: `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- The server is authoritative; clients never trust each other.
- Every packet is length-checked and validated before deserialization.
- Replication bandwidth is budgeted per connection.

## Non-goals

- Online services, matchmaking, and platform accounts.
- Voice chat in the first release.

## Tests

Replication correctness under simulated loss, latency and reordering; malformed packet fuzzing; bandwidth budget tests.

## Budgets

Per-connection bandwidth and server tick cost recorded in tests/benchmarks.
