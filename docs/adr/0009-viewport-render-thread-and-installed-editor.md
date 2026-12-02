# 0009 — The viewport renders on its own thread; the editor installs per user

- **Status:** accepted
- **Date:** 2026-11-24
- **Deciders:** @TheCyberKiddd
- **Related:** ADR 0008 (render bridge; amends its decision 3 and the
  "render on a worker thread" alternative), Photon ADR 0032; amended by
  ADR 0011 (real-time viewport)

## Context

ADR 0008 composited the viewport by submitting a frame on one UI tick and
reading it back on the next. That kept the GPU busy, but the read-back waits
for the GPU, so the UI thread waited too: at the Cinematic preset on an Intel
HD Graphics 530 (about 200 ms per frame) the whole editor ran at the path
tracer's speed, and a cold first launch froze the UI for the 16 s pipeline
compile. The editor also had no installed form: it ran from a build tree.

## Decision

1. **`render_bridge::AsyncViewport`** runs a viewport on a dedicated thread.
   That thread owns the device and makes every renderer call: creation
   (including a cold pipeline compile), scene updates, submission, and
   read-back. The owner describes what to draw (`SetScene` with keyed
   `SceneItem`s, `SetCamera`, `SetQuality`, `Resize`) and collects finished
   frames with `TakeFrame`, which swaps buffers without copying. Descriptions
   coalesce; the render thread applies the newest before each frame, diffs the
   scene by key, and sends only changed objects so refinement is not restarted
   needlessly. It sleeps once the image converges.
2. **The UI never waits on the GPU, and the GPU never waits on the UI.** The 3D
   viewport polls for a new frame on its animation tick and repaints only when
   one arrives.
3. **The viewport defaults to the Cinematic preset.** Image quality is the
   point of the viewport; the render thread keeps the editor responsive at any
   frame cost.
4. **`scripts/install.ps1`** builds Release outside the repository, installs the
   `CyberEditor` CMake component (the editor and the renderer plugin) to
   `%LOCALAPPDATA%\Programs\Cyber Labs\Cyber Engine`, and creates a "Cyber
   Engine" Start menu entry, found by Windows Search. `-Uninstall` removes both.
   No administrator rights are needed.
5. **Renderer plugin deployment is a custom target**, not a post-build step: the
   post-build copy ran only when the executable relinked and left a rebuilt
   plugin stale.
6. **Benchmarks are part of the editor executable**: `--benchmark` times the UI
   pipeline and `--gpu-benchmark` times the path tracer by stage on the default
   scene at Cinematic, both headless.

## Consequences

### Positive

- The editor stays responsive at full quality and during a cold start; the
  viewport shows "Starting Photon Renderer…" while the device is created.
- One renderer thread per viewport keeps device calls single-threaded, which
  the plugin ABI does not otherwise promise to support.
- Installed builds are reproducible and launchable like any Windows app.

### Negative

- One thread and three frame buffers per live viewport.
- A frame reaches the screen up to one UI tick after it is read back.
- Captures (`--capture`) wait in real time for convergence (bounded at 600 s).

### Neutral

- `render_bridge::Viewport` remains for synchronous use (tests, benchmarks).

## Alternatives considered

| Alternative | Why not |
|---|---|
| Keep the UI-thread read-back, paced by the last frame's GPU time | Still blocks whenever the estimate is short, and cold starts still freeze. |
| Poll `query_frame_status` on the UI thread | Removes the wait but keeps device creation and scene updates on the UI thread. |
| An MSI or MSIX installer | Needs a packaging toolchain outside the build; a per-user copy and shortcut does the job with OS APIs only (ADR 0004). |

## Follow-up

- Share one renderer thread between viewports once there are several live ones.
- Present the frame from a GPU UI backend instead of a read-back (ADR 0008).
