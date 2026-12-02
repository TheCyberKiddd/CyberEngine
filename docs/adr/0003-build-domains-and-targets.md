# 0003 — Build domains, editor builds, and game builds

- **Status:** accepted
- **Date:** 2026-11-23
- **Deciders:** @TheCyberKiddd
- **Related:** milestone M0, [build system](../architecture/build-system.md)

## Context

A commercial engine ships games that must contain no editor code, no content
pipeline, and no development-only features, while the same runtime modules
must also run inside the editor with extra capabilities. Unreal solves this
with separate Editor and Game targets and a `WITH_EDITOR` macro.

## Decision

1. **Three domains.** `runtime` (`engines/`), `developer` (`developer/`),
   `editor` (`editor/`). Runtime may depend only on runtime; developer on
   runtime and developer; editor on all three.
2. **Two build kinds.** An *editor build* (`CYBER_ENGINE_BUILD_EDITOR=ON`)
   compiles all domains with `CE_WITH_EDITOR=1`. A *game build* compiles the
   runtime domain only with `CE_WITH_EDITOR=0` and `CE_WITH_DEVELOPER=0`.
   Runtime modules are compiled separately for each build kind; there is no
   attempt to share binaries between them.
3. **Shipping implies a game build.** `CYBER_SHIPPING=ON` forces the editor
   and developer domains off and the shipping preset disables tests.
4. **Presets name the build kind.** `debug`, `release`, `profile`, and
   `debug-asan` are editor builds; `game-debug`, `game-profile`, and
   `shipping` are game builds.
5. **Macros are always 0 or 1** and configuration macros use generator
   expressions so multi-config generators are correct.

## Consequences

### Positive

- Shipping binaries cannot contain editor or developer code: the domain rule
  forbids the dependency and the build does not compile it.
- Runtime modules can still offer editor-only hooks behind `CE_WITH_EDITOR`.

### Negative

- Two full compilations of the runtime when working on both the editor and a
  game build.

### Neutral

- A `CE_WITH_EDITOR` block inside a runtime module is a code smell that review
  should challenge; editor logic belongs in `editor/`.

## Alternatives considered

| Alternative | Why not |
|---|---|
| A single build with run-time editor switch | Editor code ships in games; larger binaries and attack surface. |
| Editor as a plugin loaded into the game binary | Runtime modules still need editor hooks; the same problem moves to the ABI. |
| Directory conventions without enforcement | Leaks happen silently; the checker and the build must both refuse them. |

## Follow-up

- M1: the editor executable (`programs/cyber_editor_app`) builds only in editor
  builds, as this ADR requires.
- M6: the shipping preset produces a staged game build (`staging/`).
- M7: play-in-editor.
