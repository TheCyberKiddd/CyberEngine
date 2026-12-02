# 0008 — Render bridge and the path-traced editor viewport

- **Status:** accepted (decision 3 amended by [0009](0009-viewport-render-thread-and-installed-editor.md))
- **Date:** 2026-11-24
- **Deciders:** @TheCyberKiddd
- **Related:** milestone M1, ADR 0002 (Photon integration), ADR 0006 (UI kit),
  Photon ADR 0031 (path tracer plugin)

## Context

The editor's 3D Viewport was a placeholder. The owner asked for a default scene
rendered photorealistically by Photon. ADR 0002 requires that the engine reach
Photon only through the `cybergraphics_api` C ABI and `cyber_plugin_host`, so
the renderer stays replaceable and the engine never rebuilds against renderer
internals. The UI kit draws on the CPU into a surface the window presents
(ADR 0006).

The path tracer existed only inside a Photon sample. Photon ADR 0031 turned it
into the headless `cyber_photon_renderer` plugin, which renders offscreen and
hands frames back through `capture_screenshot`.

## Decision

1. **`cyber_render_bridge` is the only engine code that touches the ABI.** It
   exposes engine-space types (`Shape`, `Material`, `Transform`, `Sun`,
   `Camera`, `Quality`) and two classes: `Renderer`, a loaded and verified
   plugin, and `Viewport`, one device, scene, and camera. Nothing above the
   bridge sees a `cg_*` type.
2. **Coordinate convention.** The engine is Blender's: right-handed, +Z up,
   metres, XYZ Euler rotations in degrees. Photon is +Y up. The bridge converts
   points with (x, y, z) → (x, z, −y) and conjugates instance matrices,
   M′ = C·M·C⁻¹, so shapes keep their local axes. A primitive's local up is
   engine +Z, as in Blender.
3. **Read-back compositing.** The viewport submits a frame, and on the next UI
   tick reads it into a `widgets::Image`, which the draw list composites with
   the overlay text and gizmo. Frames are pipelined: the GPU renders frame
   N + 1 while the UI paints frame N.
4. **Progressive refinement drives the redraw.** The viewport ticks only while
   the plugin reports that it has not converged, or while the scene, camera,
   size, or quality changes. A still viewport stops submitting and costs no GPU
   time.
5. **The editor owns one renderer for all viewports.** `RenderService` loads the
   plugin once, from the directory that holds the executable, the first time a
   viewport is painted. The shell destroys every viewport before the service.
   `cyber_engine_deploy_renderer_plugin()` copies the plugin next to any
   program that needs it.
6. **Failure is a message, not a crash.** If the plugin is missing, the build has
   no Direct3D 12 or fxc, or device creation fails, the viewport shows the
   placeholder with the reason, and the status bar says the renderer is
   unavailable.

## Consequences

### Positive

- The editor shows Photon's path tracer (global illumination, refraction,
  reflections, a physical sky) through the stable ABI, with no Photon C++ types
  in engine code.
- The Blender convention holds everywhere above the bridge. Swapping renderers
  touches one module.
- An idle editor costs no GPU time once the image converges.
- Tests stay deterministic: the shell takes `Options::realtimeRendering`, and
  the shell tests turn it off.

### Negative

- Each frame makes one GPU-to-host copy and one CPU blit. At 1600×900 this is
  about 5.8 MB per frame, acceptable for an editor but not for shipping games.
- The UI thread waits for a frame if the GPU has not finished it by the next
  tick. On an Intel HD Graphics 530 the High preset runs at about 15 frames per
  second while the camera moves.
- The first launch on a machine compiles Photon's pipelines (about 16 s on the
  HD 530). The viewport shows "Starting Photon Renderer…" first, but the UI does
  not respond during that time.

### Neutral

- Every workspace keeps its own viewport. A viewport creates its device the
  first time it is painted, so a workspace that is never shown never creates
  one.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Link `cyber_photon` into the editor | Violates ADR 0002 and couples the editor build to renderer internals. |
| Let the plugin present into a child window | Overlays, popups, and the gizmo would fight the child window for screen space, and the plugin would need a window system. |
| Share a GPU texture with the UI | The UI kit draws on the CPU today. Revisit with a GPU UI backend. |
| Render on a worker thread | The render work runs on the GPU and is already pipelined. A thread would add synchronisation without saving work. Revisit when the bridge builds frame packets for the game runtime. |

## Follow-up

- Create devices off the UI thread so a cold pipeline compile never blocks
  input.
- Select objects by clicking in the viewport (needs a pick query in the ABI).
- Use the scene camera ("Camera View") alongside the user perspective.
- Build frame packets for the game runtime (milestone M4); the editor path stays
  as it is.
