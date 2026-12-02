# Coding standard

Cyber Engine adopts Photon Renderer's coding standard
(`docs/coding-standard.md` in the Photon repository) in full: language
subset, naming, headers, ownership and lifetimes, errors, functions, integers,
comments, tests, and formatting. One standard across both repositories means
code and engineers move between them without friction. `.clang-format` is
byte-identical to Photon's.

The rules below are additions for engine code. Where they conflict with
Photon's standard, open an ADR; do not diverge silently.

## Namespaces and includes

- Each sub-engine uses `cyber::<short>`, matching its include root
  `<cyber/<short>/...>`.
- Engine build metadata lives in `<cyber/engine/...>` (generated).
- Never include a Photon header whose visibility is `internal`
  (see [module-contract.md](architecture/module-contract.md)).

## Configuration macros

- Test engine macros with `#if CE_X`; they are always defined as 0 or 1.
- Editor-only code is wrapped in `#if CE_WITH_EDITOR` inside runtime modules
  only when it cannot live in the editor domain. Prefer moving it to `editor/`.
- Never test Photon's `CG_*` macros from engine code.

## Sub-engine services

- A sub-engine exposes its lifetime as explicit `Startup`/`Shutdown` entry
  points that `cyber_runtime` calls in manifest order. No work in static
  initializers beyond reflection registration.
- Cross-sub-engine communication uses the downward dependency or a registered
  callback interface owned by the lower module. Never an upward include.
- Per-frame work states its thread (game, render hand-off, worker, audio) in
  the function's documentation.

## Data and assets

- Anything saved to disk or sent over the network is reflected and versioned
  through `cyber_serialization`.
- Assets are referenced by `cyber_resource` handles, never by file path or raw
  pointer.

## Third-party code

- None. Only the C++ standard library, OS APIs, and Photon
  ([ADR 0004](adr/0004-third-party-policy.md)). OS types never appear in public
  headers; OS calls live in the module that owns the concern.
