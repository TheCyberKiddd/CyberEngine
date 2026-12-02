# 0012 — One shared render view for the editor, started behind a boot screen

- **Status:** accepted
- **Date:** 2026-11-25
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0007 (motion), ADR 0008 (render bridge), ADR 0009 (render
  thread; amends its decision that each viewport owns an `AsyncViewport`),
  ADR 0011 (real-time viewport)

## Context

Each 3D viewport owned its own `render_bridge::AsyncViewport`: its own render
thread, its own renderer device, its own GPU resources. Every workspace
(Layout, Modeling, Overview) has a viewport, and each started its device the
first time it was painted. Opening Modeling therefore started Photon again —
the placeholder "Starting Photon Renderer…" came back and, on a cold pipeline
cache, the user waited for a second compilation. Three workspaces could hold
three devices.

The editor also opened straight onto its UI with that placeholder in the
viewport, so the first thing a user saw was an unfinished editor.

Unreal creates one RHI device per process, shows a splash while the engine
initialises, and opens the editor with its viewport already rendering. Its
inactive viewports stop rendering in real time and keep their last image.

## Decision

1. **One render view per editor.** `RenderService` owns the renderer plugin
   and a single `AsyncViewport` (device, render thread, scene) for the shell's
   lifetime. Viewports never create one.
2. **One owner at a time.** The viewport that owns the view sends its camera,
   size, quality, preferences and scene, and collects frames. Ownership moves:
   - on a workspace switch, to the new workspace's 3D viewport (or to nobody,
     and the view idles);
   - when a viewport is clicked or scrolled;
   - when a shown viewport finds the view unowned (its owner was destroyed).
   A new owner re-sends its whole state; values the render thread already has
   (size, quality, unchanged scene items) cost nothing, because
   `AsyncViewport` now skips a resize or quality change that matches the
   device.
3. **Non-owners keep their last image**, labelled "Paused · click to render in
   real time", as Unreal's non-real-time viewports do. A viewport that has
   never rendered says so instead of starting a device.
4. **A boot screen while the renderer starts.** The editor window opens on a
   boot screen (`BootScreen`) that starts the shared view at the Layout
   viewport's real size and reports the renderer's real stages — loading the
   plugin, creating the device (noting that a first launch compiles shaders
   when it takes a while), rendering the first frame. It never invents stages:
   the progress bar eases within each stage's span and only crosses into the
   next when the renderer reports it. It ends when the first image has been
   delivered (or the renderer failed or is turned off), after at least 1.8 s
   so a warm start does not flash, and hands over with a fade-and-zoom while
   the editor rises in. The editor is not interactive behind it; Ctrl+Q quits.
5. **Captures and tests skip it** (`EditorShell::SkipIntro`); the viewport then
   starts the view itself, as before. `CyberEditor --capture <file>
   --capture-boot S` captures the boot screen S seconds into a real start.

## Consequences

### Positive

- Photon starts once per session. Switching workspaces never shows a start-up
  placeholder and never compiles pipelines again (checked by the
  `EditorShellSharesOneRendererAcrossWorkspaces` test, which counts device
  creations across four switches).
- One device's GPU memory instead of one per workspace.
- The editor opens with a rendered viewport.

### Negative

- Two 3D viewports shown at once (an area switched to 3D Viewport) cannot both
  render in real time; the one not clicked last shows its last image.
- The view is resized when ownership moves between viewports of different
  sizes; the temporal history restarts, as it does after any resize.
- Launch shows the boot screen for at least 1.8 s even when the renderer is
  ready sooner.

### Neutral

- `ViewportEditor` no longer joins a render thread on destruction; the
  `RenderService` destructor does, after every viewport is gone.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Start every workspace's viewport during boot | Still one device per viewport: three times the GPU memory and three render threads competing for the GPU. |
| Share one device across several Photon viewports | Needs a device/view split in Photon's plugin ABI. Worth doing when multiple real-time viewports are required; the ownership model here carries over. |
| A separate, borderless splash window (Unreal's) | A second native window, host and context for a few seconds of start-up; the in-window screen gives the same result and hands over seamlessly. |
| A timed splash independent of the renderer | Shows "ready" before the viewport is, and hides real progress. |

## Follow-up

- Several real-time viewports at once: a shared device with per-viewport views
  in the plugin ABI (Photon side).
- Preload further boot work (asset registry, shader cache warm-up for other
  quality presets) into the same boot stages as engine services arrive (M2).
