# cyber_editor

**Status:** active · **Domain:** editor · **Layer:** 13 · **Kind:** editor · **Milestone:** M1 — UI kit and editor shell

Editor framework: the Blender-style editor shell (top bar, area layout, status bar), editor types (3D Viewport, Outliner, Properties), selection, and later transactions with undo/redo, reflection-driven property panels, and the content browser.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/editor/` — public headers. Self-contained; namespace `cyber::editor`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

Built by `CMakeLists.txt` with `cyber_engine_add_module`; its tests are
registered with `cyber_engine_add_test` and run under `ctest`.

## 3D Viewport

The viewport path traces the scene with Photon through `cyber_render_bridge`
([ADR 0008](../../docs/adr/0008-render-bridge-and-editor-viewport.md)) in real
time ([ADR 0011](../../docs/adr/0011-real-time-viewport.md)): every frame is final,
dynamic resolution holds the Frame Rate Target preference (60 fps by default),
and a still view settles within half a second, then stops rendering. The
overlay shows the frame rate, the render resolution, and the GPU time.

The viewport presents straight from the GPU into a child window of its own,
with its readout and gizmo as layered overlays (ADR 0016); while a menu is
open it draws read-back frames instead. Navigation follows Unreal Editor's
perspective viewport ([ADR 0014](../../docs/adr/0014-unreal-viewport-navigation-and-blockout-level.md)):

| Input | Action |
|---|---|
| Right mouse + mouse | Look around |
| Right mouse + W A S D | Fly (Q / E down / up, Shift faster) |
| Right mouse + wheel | Fly speed |
| Left mouse drag | Move along the ground and turn |
| Middle mouse drag, or left + right mouse | Pan |
| Wheel | Move forward / back |
| Alt + left mouse drag | Orbit the surface under the view centre |
| Alt + right mouse drag | Dolly towards / away from it |
| Alt + middle mouse drag | Pan around it |

The header's quality menu picks a Photon preset, from Low (65 % resolution, for
weak GPUs) to Cinematic (three bounces). Properties shows a **Surface** panel for
meshes (base color, metallic, roughness, specular, transmission, IOR, emission,
pattern) and a **Sun** panel for lights (strength, angle); the light's rotation
aims the sun. Edits re-render immediately.

The renderer plugin loads from the executable's directory. Without it, or
without a Direct3D 12 GPU, the viewport shows a placeholder with the reason.
`EditorShell::Options::realtimeRendering = false` turns rendering off, which
the shell tests do.

## Default scene

`Scene::PopulateDefault` builds a sunlit 40 m court (ADR 0017): a grid floor
and four walls, a round two-step dais in the centre with four columns and a
sphere (the startup selection), raised platforms north and south with a ramp
up to each, an orange and a blue cube and two low walls, under a clear 44° sun
with sky light and light height fog, all in an "Arena" collection under the
Scene Collection. Surfaces use Photon's Grid pattern.

`CyberEditor --gpu-benchmark --view x,y,z,distance,yaw,pitch` renders the
benchmark around any orbit view (`--dump <prefix>` saves the frames).