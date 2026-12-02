# cyber_application — module contract

**Domain:** runtime
**Kind:** service
**Layer:** 5
**Order:** 106
**Status:** active
**Milestone:** M1 — UI kit and editor shell
**Owner:** @TheCyberKiddd

## Purpose

Application layer: native windows and the message pump, window events with modifiers and click counts, cursors, mouse capture and warping, clipboard, DPI awareness, system font rasterization, presenting CPU surfaces to windows, and the file-system operations the editor needs (folder listing, atomic replace, renames, Explorer, file dialogs, the UTF-8 command line).

## Public API

`include/cyber/application/`, namespace `cyber::application`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: None

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_platform`

Forbidden: `cyber_widgets`, `cyber_world`, `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- All OS windowing, cursor, clipboard, and font calls for the engine live in this module.
- Events are delivered synchronously from the OS message handler, so the host can render during a modal resize.
- Coordinates are physical pixels in the window's client area.
- No policy: the module reports what the OS does and never decides UI behaviour.

## Non-goals

- Widgets, layout, and drawing (cyber_widgets).
- Game action mapping (cyber_input).
- GPU swapchains (Photon owns them; the render bridge connects a window to Photon).

## Tests

UTF-8 conversion, key and modifier mapping, hidden-window creation and event delivery, clipboard round trip, and glyph rasterization metrics.

## Budgets

Event delivery adds no allocation per event. Present of a 1600x900 surface under 2 ms.
