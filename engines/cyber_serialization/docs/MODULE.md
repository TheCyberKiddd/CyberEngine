# cyber_serialization — module contract

**Domain:** runtime
**Kind:** service
**Layer:** 5
**Order:** 105
**Status:** active
**Milestone:** M2 — Engine services
**Owner:** @TheCyberKiddd

## Purpose

Archives and formats: Cyber Text, the text format of every .cyber file (ADR 0021), and later versioned binary and text serialization driven by reflection, schema evolution, object references, and deltas for networking and undo.

## Public API

`include/cyber/serialization/`, namespace `cyber::serialization`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: none (reflection-driven serialization will add `cyber_reflection`)

Photon Renderer: `cyber_core`, `cyber_memory`

Forbidden: `cyber_platform`, `cyber_world`, `cyber_runtime`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Every serialized stream records the schema version of each type it contains.
- Loading older data never requires the old code; upgrade paths are explicit.
- Binary output is deterministic for identical input.

## Non-goals

- File access (callers supply streams, usually from cyber_vfs).
- Network transport (cyber_network).

## Tests

serialization_cyber_text: every value type, bit-exact float round trips, errors with line and column, refusal of malformed and newer files, and corrupted-input fuzzing. Later: round trips for every reflected primitive, schema-upgrade fixtures and determinism checks.

## Budgets

Binary load throughput measured and recorded per release.
