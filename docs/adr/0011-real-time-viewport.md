# 0011 — A real-time viewport: final frames, a frame-rate target, two frames in flight

- **Status:** accepted
- **Date:** 2026-11-24
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0008 (render bridge), ADR 0009 (render thread; amends its
  decision 1's "refinement" and decision 3), ADR 0010 (preferences; replaces
  the "While Navigating" preference), Photon ADR 0033

## Context

The 3D viewport behaved like an offline renderer. At its default Cinematic
preset on an Intel HD Graphics 530 a frame took about 170 ms (under 6 fps);
the image was noisy while the camera moved, kept refining for seconds after
it stopped, and the overlay counted "samples". Edges stair-stepped during
navigation because the anti-aliasing history was cut to a few frames in
motion. A "While Navigating" preference halved the lighting resolution during
moves, so moving and still images also differed by design.

A game engine's viewport is the game's view: Unreal renders every frame as a
finished image, holds a frame rate with dynamic resolution and reconstructs
the output with TSR, and runs its render thread a frame ahead of the GPU. The
editor must behave the same on every PC, from integrated graphics to the
fastest discrete GPU, without per-machine tuning.

## Decision

1. **Every frame is final.** The viewport uses Photon's real-time frame model
   (Photon ADR 0033): lighting history bounded to half a second, the same image
   moving or still, anti-aliasing kept in motion. A still view settles within
   about 64 frames; the render thread then sleeps until something changes.
2. **A frame-rate target instead of a navigation fraction.**
   `Preferences::viewportFrameRate` (Edit ▸ Preferences ▸ Viewport ▸ Frame Rate
   Target: 30, 60 or 120 fps, or Off) becomes the renderer's GPU frame budget
   (`Viewport::SetFrameBudget`, `AsyncViewport::SetFrameBudget`,
   `cg_render_settings::frame_budget_ms`). Dynamic resolution lowers the
   render resolution down to 50% to hold it and the temporal upscaler
   rebuilds full resolution; the quality preset's features never change.
   **The default is 60 fps.** Off renders at the preset's full resolution.
   The `viewport.navigation_lighting` key is retired (ignored if present);
   `viewport.frame_rate` replaces it.
3. **Two frames in flight.** With a renderer that has
   `CG_CAPABILITY_FRAME_CAPTURE`, the render thread keeps two frames queued
   (`Viewport::SubmittedFrames`, `IsFrameDone`, `ReadFrame`): while the GPU
   renders frame n + 1 it reads frame n back and records the next. Without it,
   one frame at a time as before. A resize or quality change drops the queue.
4. **Real-time stats.** The overlay reads "Real time · Cinematic · 46 fps ·
   50% resolution · 20.6 ms GPU" while rendering and "idle" once settled.
5. **`CyberEditor --gpu-benchmark --frame-rate N [--dump <prefix>]`** measures
   with dynamic resolution, reports the average render resolution and the
   host's CPU time per frame, times only frames after the warm-up, and can save
   the last moving and still frames. The moving phase swings the camera ±20°
   around the default view so captures show the scene.

## Consequences

### Positive

- Cinematic, 1170×800, HD 530: **45.6 fps while moving** at the 60 fps target
  (was 5.5 fps), 20.6 ms of GPU time, every Cinematic feature on. The same
  setting runs at full resolution on GPUs fast enough for it.
- No visible refinement, anti-aliased edges while navigating, and a viewport
  that matches what a game build will show.
- The host spends 0.3 ms per frame recording; read-back overlaps the GPU.

### Negative

- On slow GPUs the image is reconstructed from 50% resolution and is softer
  than a full-resolution frame (sharpening compensates partly).
- One more frame of latency with two frames in flight.

### Neutral

- `Viewport::SetNavigationScale` is replaced by `SetFrameBudget`; the plugin
  still honours `navigation_lighting_scale` for other hosts.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Keep progressive refinement and add a real-time mode | The editor would show something the game never does; two paths to test. |
| Lower the default quality preset | Changes what the scene looks like; resolution is the right first lever (as in Unreal). |
| A 30 fps default (Unreal's `FrameTimeBudget` default) | Navigation feels sluggish at 30; 60 is the editor norm and slow GPUs still render at the 50% floor. |
| Triple buffering (three frames in flight) | More latency for no gain: the host's work per frame is far below the GPU's. |

## Follow-up

- Show the render thread's stats (GPU stages, resolution) in a Unreal-style
  `stat` panel.
- Present through a shared GPU texture instead of CPU read-back once the UI
  draws on the GPU.
