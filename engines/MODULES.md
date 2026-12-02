# Sub-engines

This file is generated from [`modules.json`](modules.json) by
`scripts/scaffold_modules.py`. Do not edit it by hand.

Every sub-engine is an independently buildable static library with a written
contract in `docs/MODULE.md`. A folder exists before its CMake target so the
architecture is visible from the start.

## Dependency law

1. Dependencies point downward in `order`, never upward. Engine orders start at
   100; orders 0–99 belong to Photon Renderer.
2. `runtime` code never depends on `developer` or `editor` code; `developer`
   never depends on `editor`.
3. Photon modules are reached only where their visibility admits the domain.
   Renderer internals are never visible; the renderer is reached through
   `cybergraphics_api` and `cyber_render_bridge`.
4. No module includes another module's `src/`.
5. Every Photon module name and include root is reserved.
6. `scripts/layer_check.py` enforces all of the above.

## Domains

| Domain | Folder | Ships | May depend on | Purpose |
|---|---|---|---|---|
| `runtime` | `engines/` | yes | runtime | Sub-engines that ship inside a game. Built in every configuration, including Shipping. |
| `developer` | `developer/` | no | runtime, developer | Content pipeline, cooking and automation. Used by the editor and command-line programs; never linked into a shipping game. |
| `editor` | `editor/` | no | runtime, developer, editor | The Cyber Editor and its tooling. Compiled only when CYBER_ENGINE_BUILD_EDITOR is ON. |

## Modules

| Module | Domain | Layer | Order | Kind | Status | Milestone | Engine dependencies |
|---|---|---:|---:|---|---|---|---|
| [`cyber_crash`](cyber_crash/) | runtime | 5 | 100 | service | planned | M2 | — |
| [`cyber_config`](cyber_config/) | runtime | 5 | 101 | service | planned | M2 | — |
| [`cyber_localization`](cyber_localization/) | runtime | 5 | 102 | service | planned | M2 | — |
| [`cyber_vfs`](cyber_vfs/) | runtime | 5 | 103 | service | planned | M2 | — |
| [`cyber_reflection`](cyber_reflection/) | runtime | 5 | 104 | service | planned | M2 | — |
| [`cyber_serialization`](cyber_serialization/) | runtime | 5 | 105 | service | active | M2 | — |
| [`cyber_application`](cyber_application/) | runtime | 5 | 106 | service | active | M1 | — |
| [`cyber_input`](cyber_input/) | runtime | 5 | 107 | service | planned | M2 | cyber_application<br>cyber_config |
| [`cyber_resource`](cyber_resource/) | runtime | 6 | 110 | content | planned | M3 | cyber_config<br>cyber_vfs<br>cyber_reflection<br>cyber_serialization |
| [`cyber_world`](cyber_world/) | runtime | 7 | 120 | simulation | planned | M3 | cyber_reflection<br>cyber_serialization<br>cyber_resource |
| [`cyber_physics`](cyber_physics/) | runtime | 8 | 130 | simulation | planned | M5 | cyber_resource<br>cyber_world |
| [`cyber_animation`](cyber_animation/) | runtime | 8 | 131 | simulation | planned | M5 | cyber_resource<br>cyber_world |
| [`cyber_audio`](cyber_audio/) | runtime | 8 | 132 | simulation | planned | M5 | cyber_config<br>cyber_resource<br>cyber_world |
| [`cyber_navigation`](cyber_navigation/) | runtime | 8 | 133 | simulation | planned | M7 | cyber_resource<br>cyber_world<br>cyber_physics |
| [`cyber_network`](cyber_network/) | runtime | 8 | 134 | simulation | planned | M7 | cyber_config<br>cyber_reflection<br>cyber_serialization<br>cyber_world |
| [`cyber_scripting`](cyber_scripting/) | runtime | 8 | 135 | simulation | active | M7 | cyber_serialization |
| [`cyber_widgets`](cyber_widgets/) | runtime | 8 | 136 | framework | active | M1 | cyber_config<br>cyber_localization<br>cyber_application<br>cyber_reflection<br>cyber_resource |
| [`cyber_ai`](cyber_ai/) | runtime | 9 | 140 | simulation | planned | M7 | cyber_reflection<br>cyber_resource<br>cyber_world<br>cyber_navigation |
| [`cyber_render_bridge`](cyber_render_bridge/) | runtime | 9 | 141 | integration | active | M1 | cyber_config<br>cyber_resource<br>cyber_world<br>cyber_widgets |
| [`cyber_gameplay`](cyber_gameplay/) | runtime | 10 | 150 | framework | planned | M6 | cyber_reflection<br>cyber_serialization<br>cyber_resource<br>cyber_input<br>cyber_world<br>cyber_physics<br>cyber_animation<br>cyber_audio<br>cyber_network<br>cyber_widgets<br>cyber_ai |
| [`cyber_runtime`](cyber_runtime/) | runtime | 11 | 160 | framework | planned | M6 | cyber_crash<br>cyber_config<br>cyber_localization<br>cyber_vfs<br>cyber_reflection<br>cyber_serialization<br>cyber_input<br>cyber_resource<br>cyber_world<br>cyber_physics<br>cyber_animation<br>cyber_audio<br>cyber_navigation<br>cyber_network<br>cyber_scripting<br>cyber_widgets<br>cyber_ai<br>cyber_render_bridge<br>cyber_gameplay |
| [`cyber_content_pipeline`](../developer/cyber_content_pipeline/) | developer | 12 | 200 | developer | planned | M7 | cyber_config<br>cyber_vfs<br>cyber_reflection<br>cyber_serialization<br>cyber_resource |
| [`cyber_editor`](../editor/cyber_editor/) | editor | 13 | 300 | editor | active | M1 | cyber_application<br>cyber_config<br>cyber_reflection<br>cyber_serialization<br>cyber_input<br>cyber_resource<br>cyber_world<br>cyber_widgets<br>cyber_render_bridge<br>cyber_runtime<br>cyber_content_pipeline |

## Programs

| Program | Domain | Status | Milestone | Links |
|---|---|---|---|---|
| [`cyber_launcher`](../programs/cyber_launcher/) | runtime | planned | M6 | cyber_runtime |
| [`cyber_crash_reporter`](../programs/cyber_crash_reporter/) | runtime | planned | M2 | cyber_core, cyber_platform |
| [`cyber_cook`](../programs/cyber_cook/) | developer | planned | M7 | cyber_content_pipeline |
| [`cyber_editor_app`](../programs/cyber_editor_app/) | editor | active | M1 | cyber_application, cyber_widgets, cyber_editor |

## Photon Renderer modules

Provided by the renderer repository. Names and include roots are reserved.

| Module | Include root | Visibility to the engine |
|---|---|---|
| `cyber_core` | `cyber/core/` | runtime |
| `cyber_math` | `cyber/math/` | runtime |
| `cyber_memory` | `cyber/memory/` | runtime |
| `cyber_platform` | `cyber/platform/` | runtime |
| `cyber_perf` | `cyber/perf/` | runtime |
| `cyber_jobs` | `cyber/jobs/` | runtime |
| `cyber_stability` | `cyber/stability/` | internal |
| `cyber_rhi` | `cyber/rhi/` | internal |
| `cyber_shaders` | `cyber/shaders/` | developer |
| `cyber_assets` | `cyber/assets/` | developer |
| `cyber_scene` | `cyber/scene/` | internal |
| `cyber_renderer` | `cyber/renderer/` | internal |
| `cyber_ui` | `cyber/ui/` | internal |
| `cyber_capture` | `cyber/capture/` | internal |
| `cyber_graphics` | `cyber/graphics/` | internal |
| `cyber_software_renderer` | `cyber/software/` | internal |
| `cyber_plugin_host` | `cyber/plugin_host/` | runtime |

Visibility: `runtime` — any domain; `developer` — developer and editor domains
only; `internal` — never linked by the engine.

## Contracts

| Contract | Provider | Public API | Visibility | Purpose |
|---|---|---|---|---|
| `cybergraphics_api` | Photon Renderer | `include/cybergraphics/` | runtime | Stable C ABI implemented by every Photon renderer plugin. The only binary-stable renderer interface. |

## Milestones

| Milestone | Title | Goal |
|---|---|---|
| M0 | Structure | Repository layout, module contracts, build scaffolding, Photon integration, and enforcement tooling. |
| M1 | UI kit and editor shell | Application layer (windows, input, fonts), the widgets UI kit with a CPU draw-list backend, the Blender-style editor shell, and the engine test runner. |
| M2 | Engine services | Crash engine and reporter, configuration, localization, virtual file system, reflection, serialization, input. |
| M3 | Content and world | Resource engine and world engine: assets load asynchronously into a streamed entity world. |
| M4 | First frame | Render bridge: a world renders through Photon via the stable ABI, on both the GPU and software renderers. |
| M5 | Simulation | Physics, animation, and audio sub-engines integrated with the world. |
| M6 | Playable runtime | Runtime loop, gameplay framework, widgets, and the shipping launcher: a playable build end to end. |
| M7 | Production | Content pipeline and cooker, editor, networking, scripting, navigation, and AI. |
