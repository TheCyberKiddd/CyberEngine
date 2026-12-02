# cyber_reflection — module contract

**Domain:** runtime
**Kind:** service
**Layer:** 5
**Order:** 104
**Status:** planned
**Milestone:** M2 — Engine services
**Owner:** @TheCyberKiddd

## Purpose

Run-time type information without C++ RTTI: type registry, classes, structs, enums, properties, functions, and metadata, produced by the reflection code generator in tools/reflect.

## Public API

`include/cyber/reflection/`, namespace `cyber::reflection`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: None

Photon Renderer: `cyber_core`, `cyber_memory`

Forbidden: `cyber_platform`, `cyber_world`, `cyber_runtime`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Works with C++ RTTI and exceptions disabled.
- Type identity is stable across builds and processes (name-hash based), so it can be serialized.
- Registration is static and complete before main() returns control to the engine loop.
- Generated code is deterministic; the same input produces byte-identical output.

## Non-goals

- Serialization formats (cyber_serialization).
- Scripting bindings (cyber_scripting).
- Editor property panels (editor/cyber_editor).

## Tests

Registry lookups, property get/set, inheritance queries, enum round trips, and generator golden files.

## Budgets

Type lookup by id is O(1). Registry memory reported per module.
