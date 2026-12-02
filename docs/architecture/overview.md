# Architecture overview

Cyber Engine is assembled from sub-engines: independently buildable static
libraries with one responsibility each, a written contract, and a fixed place
in a downward-only dependency graph. Photon Renderer supplies the foundation
modules underneath and the renderer beside it.

## The shape

```text
 programs/   cyber_launcher   cyber_editor_app   cyber_cook   cyber_crash_reporter
                  │                  │                │
 ─ editor ────────┼──────────── cyber_editor ─────────┼────────────────────── 300
 ─ developer ─────┼──────── cyber_content_pipeline ───┘ ──────────────────── 200
 ─ runtime ───────┤
                  ▼
 L11   cyber_runtime                       engine loop, start-up, shutdown   160
 L10   cyber_gameplay                      game framework                    150
 L9    cyber_ai          cyber_render_bridge ──► cybergraphics_api (Photon)  140
 L8    cyber_physics  cyber_animation  cyber_audio  cyber_navigation
       cyber_network  cyber_scripting  cyber_widgets                         130
 L7    cyber_world                         entities, levels, streaming       120
 L6    cyber_resource                      asset identity, loading, budgets  110
 L5    cyber_crash  cyber_config  cyber_localization  cyber_vfs
       cyber_reflection  cyber_serialization  cyber_application
       cyber_input                                                           100
 ─────────────────────────────── Photon Renderer ─────────────────────────────
 L1    cyber_platform  cyber_perf  cyber_jobs                                 10
 L0    cyber_core  cyber_math  cyber_memory                                    0
```

The diagram is conceptual. The authoritative graph, with every allowed
dependency, is [`engines/modules.json`](../../engines/modules.json), rendered to
[`engines/MODULES.md`](../../engines/MODULES.md).

## Three domains

| Domain | Folder | Ships in a game | Purpose |
|---|---|---|---|
| runtime | `engines/` | yes | Everything a game needs at run time. |
| developer | `developer/` | no | Content pipeline, cooking, automation. |
| editor | `editor/` | no | The editor framework. |

Runtime code never depends on developer or editor code. An editor build
compiles every domain with `CE_WITH_EDITOR=1`; a game build compiles the runtime
domain only. See [ADR 0003](../adr/0003-build-domains-and-targets.md).

## What the engine owns, and what Photon owns

| Concern | Owner |
|---|---|
| Process, `main()`, OS window, input loop | Engine (`programs/`, `cyber_runtime`, Photon `cyber_platform` services) |
| Crash capture for the whole process | Engine (`cyber_crash`) |
| Configuration and console variables | Engine (`cyber_config`) |
| Asset identity, loading, lifetime | Engine (`cyber_resource`) |
| World, simulation, gameplay | Engine |
| GPU device, queues, swapchain, renderer resources | Photon |
| Rendering techniques, render graph, shaders | Photon |
| Foundation types, allocators, jobs, profiling | Photon (`cyber_core` … `cyber_jobs`), shared by both |

The boundary is specified in [photon-boundary.md](photon-boundary.md) and
[ADR 0002](../adr/0002-photon-integration-and-ownership.md).

## Data flow of a frame

```text
game thread
  input sample (cyber_input)
  -> fixed-step simulation (cyber_physics) and variable-step systems (cyber_world)
  -> animation, audio, AI, gameplay
  -> extraction into an immutable frame packet (cyber_render_bridge)
  -> hand-off through cybergraphics_api
Photon render thread
  -> scene update, culling, render graph, command recording, submit, present
```

The game thread never waits on the render thread in steady state. A permanent
single-threaded mode runs the same stages in order on one thread and is the
reference for debugging.

## Start-up and shutdown

`cyber_runtime` starts sub-engines in manifest order and stops them in exact
reverse order. `cyber_crash` is first up and last down, so a failure anywhere
in start-up or shutdown is captured. A sub-engine that fails to start causes
the ones already started to shut down cleanly, and the failure is reported with
its code and message.

## Enforcement

- `scripts/layer_check.py` validates the manifest, domain rules, Photon
  visibility, reserved names, CMake declarations, and includes.
- `scripts/check_structure.py` validates the repository layout.
- CMake adds a module only when its manifest status leaves `planned`, so the
  manifest and the build cannot drift apart.
