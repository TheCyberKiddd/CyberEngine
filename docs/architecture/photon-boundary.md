# The Photon boundary

Photon Renderer is a separate product with its own repository, version, and
release cycle. This document is the engine side of Photon's integration
contract (`docs/architecture/integration.md` in the Photon repository).

## Two kinds of dependency

1. **Foundation modules, linked statically.** `cyber_core`, `cyber_math`,
   `cyber_memory`, `cyber_platform`, `cyber_perf`, and `cyber_jobs` are the
   engine's foundation. The engine does not duplicate them. Their C++ headers
   are source-compatible within a Photon release but are not a binary SDK.
2. **The renderer, through the stable ABI only.** The engine reaches rendering
   exclusively through `include/cybergraphics/` (C types, versioned structs,
   opaque handles, one plugin entry point) and `cyber_plugin_host`, inside
   `cyber_render_bridge`. Photon's renderer internals are never linked.

## Consumption modes

| Mode | How | When |
|---|---|---|
| SOURCE | `add_subdirectory` of a Photon tree, `EXCLUDE_FROM_ALL` | Day-to-day development of both repositories. |
| PACKAGE | `find_package(CyberGraphics CONFIG)` | Build machines and binary SDK consumers. |

Both produce the same `cyber::*` targets. In SOURCE mode the engine sets
Photon's documented parent-project options: tests, samples, tools, and install
rules off; plugins on (`CYBER_ENGINE_PHOTON_BUILD_PLUGINS`).

The minimum Photon version is `external.minimum_version` in
`engines/modules.json`. Configuration fails if the version is older or a
required target is missing.

Photon's package exports `cyber::plugin_host` (see its `cmake/CyberPackage.cmake`),
so `cyber_render_bridge` builds in both modes. Photon's integration guide omits
it from the install-tree listing; that document should be corrected on the
Photon side.

## Shared build settings

Options that must agree across the process use Photon's names, so one cache
entry drives both projects: `CYBER_SHIPPING`, `CYBER_NO_EXCEPTIONS`,
`CYBER_NO_RTTI`, `CYBER_MSVC_STATIC_RUNTIME`, `CYBER_ENABLE_ASAN/UBSAN/TSAN`,
and `CYBER_WARNINGS_AS_ERRORS`. The MSVC runtime is pinned before Photon is
added. Engine-wide compile definitions are applied after Photon is added so
they never leak into the renderer's build.

Photon's public headers branch on `CG_SHIPPING`, `CG_DEBUG`, `CG_PLATFORM_*`
and `CG_ASAN/UBSAN/TSAN`, but Photon defines them only inside its own
directory. The engine therefore defines the same macros, with Photon's exact
conditions, for engine code (`cmake/CyberEngineCompiler.cmake`); otherwise a
Photon header would compile with a different meaning in each project. Engine
code never tests these macros itself.

## Ownership

| Engine owns | Photon owns |
|---|---|
| The process, `main()`, the OS window, the input loop | The GPU device, queues, swapchain |
| Frame timing and delta time | Renderer threads and renderer memory |
| Deciding when to resize and present | Recovering from resize, minimize, device lost |
| Asset identity, loading, lifetime (`cyber_resource`) | GPU residency of render resources |
| Process-wide crash capture (`cyber_crash`) | GPU diagnostics, contributed to crash reports |
| Configuration and console variables (`cyber_config`) | Renderer settings, exposed through the ABI |
| Game UI framework (`cyber_widgets`) | Immediate-mode debug overlay (`cyber_ui`) |

## Overlaps resolved

Photon was designed to run standalone, so it plans some services the engine
must own in an engine-hosted process. The resolution, recorded in
[ADR 0005](../adr/0005-process-wide-service-ownership.md):

- **Crash handling.** One process, one crash handler: `cyber_crash`. Photon's
  planned `cyber_stability` crash handler must be installable only when Photon
  is the host (its samples and tools). Inside the engine, Photon contributes
  device-lost data and GPU breadcrumbs through a context-provider callback.
- **Console variables.** `cyber_config` is the single registry. Photon's
  renderer settings are bound to it by `cyber_render_bridge` through the ABI;
  Photon's planned `cyber_ui` console renders engine variables through a host
  callback when embedded.
- **Asset database.** `cyber_resource` is the authority for asset identity and
  lifetime. Photon's `cyber_assets` is used by the developer-domain content
  pipeline as a format and cooking library.

## Rules

- Never include `cyber/rhi/`, `cyber/renderer/`, `cyber/scene/`, or any other
  `internal` Photon header from engine code.
- Never pass C++ objects, exceptions, or STL types across `cybergraphics_api`.
- Never let Photon create the OS window.
- Never build the engine with a different MSVC runtime than the renderer plugin.
