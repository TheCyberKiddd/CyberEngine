# cyber_crash — module contract

**Domain:** runtime
**Kind:** service
**Layer:** 5
**Order:** 100
**Status:** planned
**Milestone:** M2 — Engine services
**Owner:** @TheCyberKiddd

## Purpose

Crash engine. Sole owner of process-wide crash capture: unhandled exceptions, signals, pure-virtual and invalid-parameter handlers, fatal asserts, out-of-memory, and hangs. Writes minidumps and a crash context (build, breadcrumbs, recent log, registered providers) and hands off to the out-of-process crash reporter.

## Public API

`include/cyber/crash/`, namespace `cyber::crash`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: None

Photon Renderer: `cyber_core`, `cyber_memory`, `cyber_platform`

Forbidden: `cyber_world`, `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Exactly one crash handler is installed per process, and this module owns it.
- The crash path performs no heap allocation and takes no locks that ordinary code can hold.
- Diagnostics from other sub-engines and from Photon reach the report through registered context providers, never by the crash engine calling into them.
- A crash report is written within a bounded time even when the crashing thread holds the allocator lock.

## Non-goals

- Crash report upload and the user-facing dialog (programs/cyber_crash_reporter).
- GPU validation and device-lost recovery (Photon owns them and contributes context).
- Symbol server and backend ingestion.

## Tests

Deliberate access violation, stack overflow, abort, fatal assert, and hang-detector smoke tests run in child processes; minidump presence and context fields are verified.

## Budgets

Handler install under 1 ms. Report written within 2 s. Zero allocations on the crash path.
