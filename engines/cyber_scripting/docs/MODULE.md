# cyber_scripting — module contract

**Domain:** runtime
**Kind:** simulation
**Layer:** 8
**Order:** 135
**Status:** active
**Milestone:** M7 — Production
**Owner:** @TheCyberKiddd

## Purpose

Scripting engine: embedded CPython (ADR 0022), the cyber Python package and its node library, Python-to-graph translation for Flow, Flow files and the Flow runtime behind FlowHost; later hot reload and sandboxing.

## Public API

`include/cyber/scripting/`, namespace `cyber::scripting`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_serialization`

Photon Renderer: `cyber_core`, `cyber_memory`, `cyber_platform`

CPython 3.14, privately: the one exception to ADR 0004 (ADR 0022).

Forbidden: `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Scripts reach engine code only through explicitly exposed functions (the `_cyber` module and `FlowHost`).
- No Python type or header appears in a public header; Python is included only through `src/python_include.h`.
- One interpreter per process, used from the thread that started it.
- A script error is reported with source location and never terminates the process.
- Script execution time is budgeted per frame.

## Non-goals

- Visual scripting editor (editor/cyber_editor).

## Tests

`scripting_python` runs the `cyber` package's own tests inside the embedded interpreter (translation round trips, layout, the node library, the runtime), then drives Flows from C++ through a FlowHost and checks error reporting. `scripting_flow_graph` reads and writes graphs and the node library without Python. Later: sandbox escape attempts and hot reload with live state.

## Budgets

Native-to-script call overhead recorded in tests/benchmarks.
