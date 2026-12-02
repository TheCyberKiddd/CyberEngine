# cyber_content_pipeline — module contract

**Domain:** developer
**Kind:** developer
**Layer:** 12
**Order:** 200
**Status:** planned
**Milestone:** M7 — Production
**Owner:** @TheCyberKiddd

## Purpose

Content pipeline: source import, derived-data cache, per-platform cooking, shader compilation for cooked content, and package building. Uses Photon cyber_assets for format decoding.

## Public API

`include/cyber/content_pipeline/`, namespace `cyber::content_pipeline`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_config`, `cyber_vfs`, `cyber_reflection`, `cyber_serialization`, `cyber_resource`

Photon Renderer: `cyber_core`, `cyber_memory`, `cyber_platform`, `cyber_perf`, `cyber_jobs`, `cyber_assets`, `cyber_shaders`

Forbidden: `cyber_runtime`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Cooking is deterministic: identical source and settings produce byte-identical output.
- Every derived artifact is keyed by the hash of its inputs and the cooker version.
- Never linked into a shipping build.

## Non-goals

- Run-time loading (cyber_resource).
- Editor import dialogs (editor/cyber_editor).

## Tests

Determinism checks, cache hit/miss correctness, incremental cook, and per-platform golden packages.

## Budgets

Incremental cook time for a one-asset change recorded per release.
