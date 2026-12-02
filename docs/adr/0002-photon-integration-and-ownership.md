# 0002 — Photon Renderer integration and ownership

- **Status:** accepted
- **Date:** 2026-11-23
- **Deciders:** @TheCyberKiddd
- **Related:** milestone M0, [Photon boundary](../architecture/photon-boundary.md),
  Photon ADR 0003 (integration and packaging)

## Context

Photon Renderer is a separate product. Its integration contract offers two
consumption modes (source and package) with identical targets, and a stable C
ABI (`cybergraphics_api`) for renderer plugins. It also provides the
foundation modules (core, math, memory, platform, perf, jobs) that any engine
on top of it needs.

The engine must use Photon without coupling to renderer internals, so Photon
can evolve its RHI, render graph, and backends freely, and so the renderer can
ship as a plugin.

## Decision

1. **Support both modes.** `CYBER_ENGINE_PHOTON_MODE` selects SOURCE
   (`add_subdirectory`, `EXCLUDE_FROM_ALL`) or PACKAGE
   (`find_package(CyberGraphics CONFIG)`).
2. **Explicit search order in SOURCE mode.** Explicit path, then
   `PHOTON_RENDERER_DIR`, then `external/PhotonRenderer` (the submodule
   location), then a side-by-side `../PhotonRenderer`. The chosen path is
   logged.
3. **Verify, do not assume.** Configuration checks the Photon version against
   `external.minimum_version` in the manifest and verifies every required
   target exists.
4. **Foundation linked, renderer behind the ABI.** Engine modules may link
   Photon modules with `runtime` visibility. Renderer internals are
   `internal` and never linked. Only `cyber_render_bridge` links
   `cybergraphics_api` and `cyber_plugin_host`.
5. **Shared options use Photon's names**, so one cache entry configures both
   projects; the MSVC runtime is pinned before Photon is added; engine
   compile definitions are added after Photon so they do not leak into it.
6. **Engine owns the process, Photon owns the device**, exactly as Photon's
   integration contract specifies.

## Consequences

### Positive

- Photon can change everything behind its ABI without breaking the engine.
- Renderer plugins (GPU and software) are interchangeable at run time.
- One configuration switch keeps exception, RTTI, runtime, and sanitizer
  settings consistent across the process.

### Negative

- Foundation module C++ APIs are shared; a breaking change there affects
  both products and needs coordinated releases.
- SOURCE mode builds part of Photon inside the engine build.

### Neutral

- Until the repositories are under version control, the side-by-side
  checkout is the working layout. Moving Photon to `external/PhotonRenderer`
  as a submodule needs no build change.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Copy Photon into the engine repository | Forks the renderer; upgrades become merges; breaks Photon's own history and CI. |
| Link `cyber::renderer` directly | Couples the engine to renderer internals; prevents plugin delivery; Photon's own contract reserves that only for transitional use. |
| Engine-owned foundation modules | Duplicates core types; conversions at every boundary. |
| Only PACKAGE mode | Cross-repository debugging becomes slow. |

## Follow-up

- Photon: correct its integration guide's install-tree listing to include
  `cyber_plugin_host` (it is already exported).
- M3: `cyber_render_bridge` declares a build dependency on the selected
  plugin targets so they build with `EXCLUDE_FROM_ALL` in effect.
