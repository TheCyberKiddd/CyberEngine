# cyber_render_bridge

**Status:** active · **Domain:** runtime · **Layer:** 9 · **Kind:** integration · **Milestone:** M1 — UI kit and editor shell

The only path from the engine to Photon. Selects and loads the renderer plugin, extracts world and UI state into immutable frame packets, maps engine resources to renderer handles, and binds renderer settings to configuration.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header. The decisions behind
it are in [ADR 0008](../../docs/adr/0008-render-bridge-and-editor-viewport.md).

## Layout

- `include/cyber/render_bridge/` — public headers. Self-contained; namespace `cyber::render_bridge`.
  - `types.h` — engine-space scene types: `Shape`, `Material`, `Transform`, `Sun`, `Camera`, `Quality`, `FrameStats`.
  - `renderer.h` — `Renderer` (a loaded, verified plugin) and `Viewport` (one device, scene and camera).
  - `async_viewport.h` — `AsyncViewport`: a viewport rendered on its own thread; the owner describes the scene and camera and collects finished frames.
  - `conversion.h` — the engine-to-renderer coordinate conversion, exposed for tests and tools.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

## Usage

```cpp
auto renderer = render_bridge::Renderer::Load(pluginPath, allocator);
auto viewport = render_bridge::Viewport::Create(renderer.Value(), 1280, 720, allocator);
render_bridge::Viewport& view = viewport.Value();
auto cube = view.AddObject(render_bridge::Shape::Box, transform, material);
view.SetCamera(camera);
view.SetFrameBudget(16.667f);        // hold 60 fps with dynamic resolution (0: full resolution)
view.Submit();                       // frame 0 on the GPU
view.Submit();                       // frame 1 queued behind it
view.ReadFrame(0, pixels, 1280);     // frame 0 into host memory while the GPU renders frame 1
view.Submit();                       // frame 2 ...
```

Every frame is final (real-time frame model, ADR 0011): keep two frames in
flight with `ReadFrame` when `SupportsFrameCapture()` is true, otherwise read
the previous frame with `ReadLatest` before submitting the next. Stop
submitting once `Stats().converged` (the view has settled) and nothing has
changed.

## Conventions

Blender's: right-handed, +Z up, metres, XYZ Euler rotations in degrees. Shapes
match Blender's primitives: a sphere of radius 1, a cube with half extent 1, a
cylinder of radius 1 and depth 2 along Z, and an infinite ground plane at z = 0.
Scale through the transform.

## Plugin

`CYBER_ENGINE_RENDERER_PLUGIN` names the plugin target, currently Photon's
`cyber_photon_renderer_plugin`. It is empty when the build has no Direct3D 12 or
fxc. `cyber_engine_deploy_renderer_plugin(<target>)` copies the plugin next to a
program's executable.

## Tests

- `render_bridge_conversion` — axis conversion, Euler order, view and projection matrices.
- `render_bridge_viewport` — loads the real plugin and path traces a scene from
  engine space; skips without Direct3D 12.
