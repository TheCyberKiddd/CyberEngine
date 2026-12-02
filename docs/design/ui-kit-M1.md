# UI kit and editor shell — M1 design note

Modules: `cyber_application`, `cyber_widgets`, `cyber_editor`,
program `cyber_editor_app`. Architecture: [ADR 0006](../adr/0006-ui-kit-architecture.md).

## 1. Goal

A professional, Blender-style editor shell that runs today without Photon:

- native window with live resize, DPI awareness, dark title bar;
- screen made of rounded areas separated by draggable gaps;
- top bar with menus and rounded workspace tabs, and a status bar;
- three editors: 3D Viewport (black placeholder until Photon is connected),
  Outliner, and Properties;
- each area's editor type switchable from its header, as in Blender;
- Properties with an Object tab: name field, Transform panel (Location,
  Rotation, Scale) of drag-to-edit number fields, Visibility panel;
- smooth: event-driven redraw, animated panels and scrolling, no flicker.

## 2. Interaction model (follows Blender)

| Control | Interaction |
|---|---|
| Number field | Drag left/right to change; **Shift** = 10× finer; **Ctrl** = snap. Cursor hides and the drag is unbounded (the cursor is warped back each move), then reappears where the drag started. Click without dragging = type a value (arithmetic expressions accepted, e.g. `2*3+1`). Hover shows ‹ › arrows; clicking them steps the value. **Ctrl+Wheel** steps. **Esc** while dragging or typing restores the original value. |
| Text field | Click to edit, caret placed under the mouse. Shift/Ctrl selection and word jumps, Ctrl+A/C/X/V, Home/End. **Enter** commits, **Esc** cancels, clicking away commits. |
| Panel | Click the header to collapse or expand, animated. |
| Area gap | Hover shows a resize cursor; drag to resize neighbouring areas. |
| Editor type | Header button opens a menu of editor types; choosing one swaps the area's editor. |
| Menus | Click to open; moving across the menu bar while open switches menus; arrow keys, Enter, Esc. |
| Tooltips | Shown after a short hover delay; hidden on move or press. |

## 3. Structure

```text
cyber_application        OS layer (Win32 now)
  Application            DPI awareness, window class, message pump, timing info
  NativeWindow           window, events, cursors, capture, warp, present
  SystemFont             glyph rasterization and kerning through the OS
  Clipboard, UTF-8       text interchange

cyber_widgets            the kit (no OS calls)
  Context                tree root, routing, focus, capture, hover, popups,
                         tooltips, animation, relative-mouse mode, redraw
  Host                   interface to a window (WindowHost) or offscreen (OffscreenHost)
  Theme                  palette and metrics (Blender default dark palette)
  DrawList, Rasterizer   backend-neutral commands; CPU anti-aliased backend
  Font                   glyph atlas, measuring, ellipsis, caret mapping
  Controls               Label, Button, NumberField, TextField, Checkbox, Panel,
                         PropertyGroup, ScrollView, TreeView, MenuBar,
                         PopupMenu, TabBar, VerticalTabs, AreaSplit, Area

cyber_editor             editor shell (editor domain)
  Scene model            objects with transforms and visibility, selection
  Editors                Viewport3D, Outliner, Properties; editor-type registry
  EditorShell            top bar, area layout, status bar
```

## 4. Frame and threading

Single UI thread. The window procedure delivers events synchronously to the
context; during a modal resize the shell renders from the resize event so the
window repaints live. The main loop waits for messages while idle and runs at
the display refresh rate only while something animates or a drag is active.

Per frame: layout (whole tree, cheap at UI sizes) → paint into a draw list →
rasterize into a BGRA surface → present (`SetDIBitsToDevice`).

## 5. Failure modes

| Failure | Handling |
|---|---|
| Window or font creation fails | `Result` error with code and static message; the app logs and exits non-zero. |
| Glyph missing from the font | Rendered as the font's default glyph; measured consistently. |
| Allocation failure in a container | The operation is skipped and the frame still renders; asserted in debug. |
| Invalid number expression | Edit is discarded and the previous value kept. |

## 6. Tests and budgets

Headless tests through the offscreen host: rasterizer pixel results, font
measurement, number-field drag/shift/ctrl/escape/click-to-type, expression
evaluation, text editing, splitter dragging, panel collapse, tree selection,
menu open/close, and an editor-shell smoke render.

Budgets (reference machine, 1600×900, scale 1.0): full frame (layout + paint +
raster) under 8 ms; idle CPU zero.

## 7. Status

Implemented: everything in sections 1–3. Verified:

- 37 tests across `application_utf8`, `application_platform`,
  `widgets_rendering`, `widgets_interaction`, and `editor_shell`.
- Interactive window: opens, renders, stays responsive, and exits cleanly on
  the title-bar close button.
- Headless capture: `CyberEditor --capture frame.bmp` renders the default
  layout.
- Full frame (layout + paint + CPU raster) at 1600×900, measured by
  `EditorShellFrameStaysWithinBudget`: 1.4 ms in Release (budget 8 ms),
  8.0 ms in Debug. Idle cost: zero frames.
- Game build (`game-debug`): the editor domain and editor program are excluded
  and the runtime suites pass.

## 8. Visual language and motion

See [ADR 0007](../adr/0007-visual-language-and-motion.md). Ember is the default
theme and Classic the Blender palette; both are data only. Motion uses two
primitives, `Smoothed` (follows targets) and `Timeline` (one-shot transitions),
always on elapsed time and always presentation-only, so layout and hit tests
use final positions. Measured after the Ember work: 4.6 ms per full frame in
Release at 1600×900 (budget 8 ms); idle is still zero frames.

## 9. Deferred

- GPU backend through Photon (render bridge milestone).
- Splitting and joining areas by dragging corners; maximizing an area.
- Dragging vertically across X/Y/Z to edit several fields at once.
- Undo/redo (needs editor transactions).
- Portable font rasterizer, complex-script shaping, IME composition.
- Keyboard navigation between fields (Tab order beyond commit).
