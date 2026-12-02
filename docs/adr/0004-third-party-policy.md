# 0004 — No third-party libraries

- **Status:** accepted (revised 2026-11-23; replaces the earlier "allowed under review" policy)
- **Date:** 2026-11-23
- **Deciders:** @TheCyberKiddd
- **Related:** milestone M0, [THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md)

## Context

The first version of this ADR allowed vetted, permissively licensed
third-party libraries behind engine wrappers. The owner has ruled that out:
Cyber Engine, like Photon Renderer, builds what it needs.

## Decision

1. **No third-party libraries** in the engine: none vendored, none fetched,
   none linked, in runtime, developer, or editor code.
2. **Allowed dependencies:** the C++ standard library, operating system and
   platform SDK APIs (Win32, GDI, DWM, and later the equivalents on other
   platforms), and first-party Cyber Labs code (Photon Renderer).
3. **When something is needed, it is written in-house** as a sub-engine or a
   part of one, with a contract, tests, and a design note: physics, audio
   codecs, compression, text rasterization, scripting, and so on.
4. **OS services are wrapped.** OS APIs are called only from the module that
   owns that concern (`cyber_application` for windows, input, clipboard, and
   system fonts) and never appear in public headers.
5. **Tooling** that is not shipped and not linked (CMake, Ninja, Python for
   repository scripts, the compiler) is outside this rule.
6. **One exception: CPython** (owner, 2026-11-30). Flow's Python is real
   Python, embedded by `cyber_scripting` and shipped with games
   ([ADR 0022](0022-embedded-python-and-the-flow-language.md)). It is used
   from the installed SDK at build time, never vendored into the repository,
   and its license ships with it. No other exception exists.

## Consequences

### Positive

- Complete ownership of behaviour, quality, licensing, and supply chain.
- One codebase, one standard, no wrapper layers around foreign APIs.

### Negative

- Large subsystems (physics, codecs, text shaping) cost significant
  engineering time and must be scheduled in the roadmap.

### Neutral

- Text currently uses the OS font rasterizer through `cyber_application`. An
  in-house TrueType rasterizer replaces it before non-Windows platforms.

## Alternatives considered

| Alternative | Why not |
|---|---|
| Vetted third-party libraries behind wrappers (the earlier policy) | Rejected by the owner. |
| Package-manager dependencies | Rejected for the same reason, plus network-dependent builds. |

## Follow-up

- `third_party/` remains only as a documented, empty, forbidden location; the
  structure checker keeps it free of code.
