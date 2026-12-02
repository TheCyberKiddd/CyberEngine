# 0006 — UI kit architecture

- **Status:** accepted
- **Date:** 2026-11-23
- **Deciders:** @TheCyberKiddd
- **Related:** milestone M1, [design note](../design/ui-kit-M1.md), ADR 0002, ADR 0005

## Context

The editor and games need a professional UI toolkit: native windows, input,
text, layout, controls, and a docking-style screen layout. The editor's visual
language and interaction model follow Blender's: dark flat palette, rounded
areas separated by thin gaps, rounded workspace tabs, and number fields that
are dragged left and right to change a value.

Photon is not connected to the engine yet (that is the render bridge
milestone), so the UI cannot rely on the GPU renderer today. It must still
look and feel finished, and it must move to Photon later without rewriting a
single control.

Photon's own `cyber_platform` window was built for renderer samples. It has no
cursor shapes, mouse capture, cursor warping (needed for infinite value
dragging), clipboard, modifier state on events, or live redraw during a modal
resize.

## Decision

1. **Two modules, the Unreal split.**
   - `cyber_application` (runtime, order 106): native windows, message pump,
     cursors, mouse capture and warping, clipboard, DPI awareness, system font
     rasterization, and presenting CPU surfaces. All OS code for the UI lives
     here.
   - `cyber_widgets` (runtime, order 136): the UI kit. Retained widget tree,
     layout, event routing, focus and capture, popups, tooltips, animation,
     theme, text, draw lists, and every control. No OS calls.
2. **The engine owns its windows.** Photon's integration contract makes window
   ownership the host's job. `cyber_application` is the engine's window layer;
   Photon's `cyber_platform` window remains for Photon's samples.
3. **Widgets produce draw lists; a backend rasterizes them.** The draw list is
   backend-neutral (rounded rectangles, strokes, convex polygons, glyph runs,
   clip stack). The first backend is a CPU rasterizer with analytic
   anti-aliasing. When Photon is connected, `cyber_render_bridge` adds a GPU
   backend that consumes the same draw lists; no control changes.
4. **Event-driven redraw.** A frame is produced only when input, a timer, or an
   animation requires it, exactly like Blender. Idle editors cost no CPU.
   Animations run at the display refresh rate while active.
5. **Pixels, scaled.** All geometry is in physical pixels; theme metrics are
   multiplied by the UI scale (monitor DPI × user scale). Rectangles snap to
   whole pixels so edges are crisp; only curves are anti-aliased.
6. **Text through the OS for now.** Glyphs are rasterized by the platform font
   service (GDI grayscale on Windows) into a glyph atlas owned by widgets. A
   platform-independent rasterizer can replace it behind the same interface.
7. **Testable headless.** The context talks to the window through a `Host`
   interface. An offscreen host drives the kit in tests and in
   `cyber_editor_app --capture`, which renders a frame to an image without a
   window.

## Consequences

### Positive

- The editor looks and behaves correctly today, with zero GPU dependency.
- Controls never know which backend draws them.
- Every interaction (dragging, typing, menus, splitters) is covered by
  headless tests.

### Negative

- CPU rasterization costs a few milliseconds per full frame at high
  resolutions. Event-driven redraw keeps this off the idle path; the GPU
  backend removes it.
- GDI glyph rasterization is Windows-only until the portable rasterizer exists.

### Neutral

- `cyber_input` (game action mapping) sits beside the UI, not under it. UI
  consumes window events directly, as Slate does in Unreal.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Extend Photon's `cyber_platform` window | Puts editor policy in the renderer repository; Photon's contract already assigns window ownership to the host. |
| Immediate-mode UI (Dear ImGui style) | Excellent for debug overlays (Photon `cyber_ui`) but weaker for retained state, accessibility, animation, and large editors. |
| A private D3D11/OpenGL UI renderer in the engine | A second GPU stack beside Photon; violates ADR 0002's "Photon owns the device". |
| Third-party UI library | Look and interaction model would be fought rather than designed; ADR 0004 requires a wrapper anyway. |

## Follow-up

- M4 (render bridge): GPU draw-list backend through Photon.
- Portable font rasterizer and text shaping (complex scripts, bidirectional
  text) before non-Windows platforms.
- Area split/join by dragging area corners, multi-field drag editing, and
  undo integration are scheduled in the design note.
