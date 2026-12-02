# cyber_resource — module contract

**Domain:** runtime
**Kind:** content
**Layer:** 6
**Order:** 110
**Status:** planned
**Milestone:** M3 — Content and world
**Owner:** @TheCyberKiddd

## Purpose

Resource engine. Authority for asset identity, the asset registry, asynchronous loading and unloading, reference-counted handles, dependency graphs, streaming priorities and memory budgets, and hot reload of cooked content.

## Public API

`include/cyber/resource/`, namespace `cyber::resource`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_config`, `cyber_vfs`, `cyber_reflection`, `cyber_serialization`

Photon Renderer: `cyber_core`, `cyber_memory`, `cyber_platform`, `cyber_perf`, `cyber_jobs`

Forbidden: `cyber_world`, `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- An asset has exactly one identity (stable GUID) regardless of path or package.
- Handles are generation-checked; a stale handle is detected, never dereferenced.
- Loads never block the game thread unless the caller explicitly requests a blocking load.
- A resource is unloaded only when no handle and no dependent resource references it.

## Non-goals

- Importing source formats and cooking (developer/cyber_content_pipeline, which uses Photon cyber_assets).
- GPU residency (Photon owns it; cyber_render_bridge maps resources to renderer handles).

## Tests

Load/unload lifetimes, dependency ordering, cancellation, budget eviction, stale-handle detection, and hot-reload swaps under load.

## Budgets

Registry lookup O(1). Per-type memory budgets enforced and reported.
