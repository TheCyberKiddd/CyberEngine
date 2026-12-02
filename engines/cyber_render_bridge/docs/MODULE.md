# cyber_render_bridge — module contract

**Domain:** runtime
**Kind:** integration
**Layer:** 9
**Order:** 141
**Status:** active
**Milestone:** M1 — UI kit and editor shell
**Owner:** @TheCyberKiddd

## Purpose

The only path from the engine to Photon. Selects and loads the renderer plugin, extracts world and UI state into immutable frame packets, maps engine resources to renderer handles, and binds renderer settings to configuration.

## Public API

`include/cyber/render_bridge/`, namespace `cyber::render_bridge`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_config`, `cyber_resource`, `cyber_world`, `cyber_widgets`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_platform`, `cyber_perf`, `cyber_jobs`, `cyber_plugin_host`, `cybergraphics_api`

Forbidden: `cyber_rhi`, `cyber_renderer`, `cyber_scene`, `cyber_graphics`, `cyber_software_renderer`, `cyber_runtime`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Photon is reached only through the cybergraphics_api C ABI and cyber_plugin_host.
- A frame packet is immutable once published; the game thread never touches it again.
- The engine owns the window; Photon owns the device.
- Renderer failures arrive as result codes and become engine diagnostics, never crashes.
- An `AsyncViewport`'s device is created, used, and destroyed only on its render thread; owners exchange descriptions and frames with it under its lock and never wait for the GPU.
- Frames are final: moving and still views render alike; dynamic resolution (a GPU frame budget) trades render resolution, never features (ADR 0011).

## Non-goals

- Any rendering technique (Photon).
- Gameplay cameras (cyber_gameplay supplies the view).

## Tests

Plugin load and ABI-mismatch rejection, frame packet extraction fixtures against the software renderer, resize/minimize/device-lost handling.

## Budgets

Extraction cost per frame recorded; zero game-thread waits on the render thread in steady state.
