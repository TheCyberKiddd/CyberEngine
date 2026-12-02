# 0016 — Direct presentation for the 3D viewport, and collections

- **Status:** accepted
- **Date:** 2026-11-29
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0009 (viewport render thread), ADR 0011 (real-time
  viewport), ADR 0015, Photon ADR 0031 (plugin ABI), ADR 0038

## Context

Every viewport frame was read back from the GPU, swapped into the UI thread,
copied into the software UI surface and blitted to the window through GDI.
On an Intel HD 530 the blit alone took 9–12 ms while the renderer kept the
GPU busy (1.3 ms on an idle GPU), and the editor delivered 30–36 fps where the
renderer alone held 46–58. Photon already presents into a native window
(`set_present_target`, `wait_for_next_frame`); Unreal's editor viewports are
swapchains of their own in the same way.

The outliner showed one hard-coded collection; Blender users expect objects
grouped in collections under the Scene Collection.

## Decision

1. **The viewport presents straight to a child window.** The application
   provides `editor::ViewportSurfaces`: a Presentation child window
   (`application::ChildWindow`) that Photon's swapchain draws into, and two
   layered Overlay child windows above it. Child windows return
   `HTTRANSPARENT` to hit tests, so the mouse reaches the editor window and
   navigation is unchanged; they never take focus.
2. `render_bridge::Viewport::SetPresentTarget` / `WaitForNextFrame` wrap the
   plugin entries (one frame of latency, display pacing).
   `AsyncViewport::SetPresentTarget` switches the render thread to a present
   loop: wait for the window, take the newest camera, submit; statistics only
   (`TakePresentedFrames`), no read-back.
3. **Overlays.** The readout (top left) and the axis gizmo (top right) are
   drawn by the UI rasterizer twice, over black and over white; the difference
   gives each pixel's coverage, and the image is shown with
   `UpdateLayeredWindow`. They are redrawn only when what they show changes
   (the readout's rounded values; the camera's heading and pitch).
4. **Popups fall back.** While a popup (menu, preferences card) is open, the
   viewport detaches and draws read-back frames as before, so the UI on top
   stays visible; it re-attaches when the popup closes. A workspace switch
   hides the surfaces until a viewport places them again.
5. The application manifest declares Windows 8–11, which layered child
   windows need. Where the surfaces cannot be created, the viewport keeps the
   read-back path.
6. **Collections.** `Scene` holds collections under the Scene Collection
   (one level, as Blender's default file uses), each object linked to one or
   to the root; new objects go to the active collection (clicking a collection
   row in the outliner makes it active); a collection hidden in the viewport
   hides its objects. The default level is in an "Arena" collection.

## Consequences

- Intel HD 530, 1600x900 window, Auto: the editor's viewport delivers
  61–67 fps (was 30–36); the UI thread redraws about once a second.
- While a menu is open the viewport shows read-back frames (the old cost),
  and the first one after detaching can be a frame or two old.
- Text and gizmo drawn by other editors over the viewport would be hidden by
  its window; new viewport overlays must go through the overlay layers.