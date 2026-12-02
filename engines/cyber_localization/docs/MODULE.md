# cyber_localization — module contract

**Domain:** runtime
**Kind:** service
**Layer:** 5
**Order:** 102
**Status:** planned
**Milestone:** M2 — Engine services
**Owner:** @TheCyberKiddd

## Purpose

Localized text: string tables, culture selection, plural and gender rules, number/date formatting, and text gathering hooks for the content pipeline.

## Public API

`include/cyber/localization/`, namespace `cyber::localization`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: None

Photon Renderer: `cyber_core`, `cyber_memory`, `cyber_platform`

Forbidden: `cyber_world`, `cyber_runtime`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- User-visible text is a localized text value, never a raw string.
- Culture switches at run time without restarting the engine.
- Missing translations fall back deterministically and are reported once.

## Non-goals

- Font rasterization and text shaping (cyber_widgets).
- Translation management tooling.

## Tests

Plural rules for representative cultures, fallback chains, live culture switching, and formatting round trips.

## Budgets

Text lookup without allocation after the table is loaded.
