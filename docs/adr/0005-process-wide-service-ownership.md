# 0005 — Ownership of process-wide services

- **Status:** accepted
- **Date:** 2026-11-23
- **Deciders:** @TheCyberKiddd
- **Related:** milestone M0, [Photon boundary](../architecture/photon-boundary.md)

## Context

Photon was designed to run standalone (samples, tools, benchmark hosts), so it
plans services that are process-wide by nature:

- `cyber_stability` (planned): crash handling among its duties.
- `cyber_ui` (planned): console variables among its duties.
- `cyber_assets` (active): an asset database among its duties.

Inside an engine-hosted process, two owners of these services conflict. There
can be only one unhandled-exception filter, one console-variable namespace,
and one authority for asset identity.

## Decision

1. **Crash.** `cyber_crash` is the only crash handler in an engine process. It
   is the first service started and the last stopped. Other sub-engines and
   Photon contribute data through registered context providers (callbacks
   invoked by the crash engine with a bounded, allocation-free writer).
   Photon's crash handling must be installable only when Photon is the host
   process.
2. **Configuration.** `cyber_config` is the single console-variable registry.
   Renderer settings are exposed through `cybergraphics_api` and bound into
   `cyber_config` by `cyber_render_bridge`. When embedded, Photon's console UI
   reads and writes variables through a host callback.
3. **Assets.** `cyber_resource` is the authority for asset identity, loading,
   and lifetime. Photon's `cyber_assets` is a format, import, and cooking
   library used by `cyber_content_pipeline` (developer domain). Photon keeps
   GPU residency of resources the bridge hands it.

## Consequences

### Positive

- No double-installed handlers, duplicate variable names, or split asset
  identity.
- Photon remains fully functional standalone.

### Negative

- Photon needs host hooks (crash context provider, console callback) when its
  planned modules are built. These are Photon-side changes.

### Neutral

- If a Photon service turns out to be needed in the engine unchanged, this ADR
  is superseded by one that moves the responsibility.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Let Photon own crash handling and console variables | The renderer would own process policy, and the engine could not run without it (headless servers, cook). |
| Chain both crash handlers | Order-dependent, re-entrancy hazards on the crash path; neither can guarantee a complete report. |
| Two variable registries | Name collisions and two consoles; settings cannot be layered consistently. |

## Follow-up

- Photon: add a host-mode switch and context-provider hook to
  `cyber_stability`'s design before it is implemented.
- Photon: add a host console-variable callback to `cyber_ui`'s design.
- Photon: narrow `cyber_assets`' stated purpose from "asset database" to
  formats, import, and cooking.
