# cyber_vfs — module contract

**Domain:** runtime
**Kind:** service
**Layer:** 5
**Order:** 103
**Status:** planned
**Milestone:** M2 — Engine services
**Owner:** @TheCyberKiddd

## Purpose

Virtual file system: mount points, loose and packaged file sources, package archives with compression and encryption, and a prioritized asynchronous I/O scheduler.

## Public API

`include/cyber/vfs/`, namespace `cyber::vfs`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: None

Photon Renderer: `cyber_core`, `cyber_memory`, `cyber_platform`, `cyber_perf`, `cyber_jobs`

Forbidden: `cyber_resource`, `cyber_world`, `cyber_runtime`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Engine code addresses files by virtual path only; physical paths never leave this module.
- Every asynchronous request carries a priority and can be cancelled.
- Loose files and packaged files behave identically to callers.

## Non-goals

- Asset identity and lifetime (cyber_resource).
- Building packages (developer/cyber_content_pipeline).

## Tests

Mount precedence, archive reads with compression, cancellation, priority ordering under load, and path normalization.

## Budgets

Sustained read throughput within 10% of the raw device on packaged data.
