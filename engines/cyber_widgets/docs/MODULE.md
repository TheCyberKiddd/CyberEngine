# cyber_widgets — module contract

**Domain:** runtime
**Kind:** framework
**Layer:** 8
**Order:** 136
**Status:** active
**Milestone:** M1 — UI kit and editor shell
**Owner:** @TheCyberKiddd

## Purpose

The UI kit: retained widget tree, layout, event routing, focus and mouse capture, popups, tooltips, animation, theme, text, backend-neutral draw lists with a CPU rasterizer, and the controls and screen layout used by the editor and games.

## Public API

`include/cyber/widgets/`, namespace `cyber::widgets`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: `cyber_config`, `cyber_localization`, `cyber_application`, `cyber_reflection`, `cyber_resource`

Photon Renderer: `cyber_core`, `cyber_math`, `cyber_memory`, `cyber_platform`, `cyber_perf`

Forbidden: `cyber_runtime`, `cyber_render_bridge`

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

- Widgets produce draw lists; they never call the renderer or the OS directly.
- All OS access goes through the Host interface, so every control runs headless in tests.
- Redraw is event-driven; an idle UI produces no frames.
- Geometry is in physical pixels; theme metrics scale with DPI and rectangles snap to whole pixels.
- All displayed text becomes localized text once cyber_localization exists.

## Non-goals

- Photon's immediate-mode debug overlay (Photon cyber_ui).
- Editor-specific panels and editors (editor/cyber_editor).
- Game action mapping (cyber_input).

## Tests

Headless tests through an offscreen host: rasterizer pixels, font measurement, number-field drag/precision/snap/escape/typing, expression evaluation, text editing, splitter dragging, panel collapse, tree selection, and menus.

## Budgets

Full frame (layout, paint, CPU raster) at 1600x900 under 8 ms; zero CPU when idle.
