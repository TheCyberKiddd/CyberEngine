# 0001 — Repository and sub-engine architecture

- **Status:** accepted
- **Date:** 2026-11-23
- **Deciders:** @TheCyberKiddd
- **Related:** milestone M0, [overview](../architecture/overview.md),
  [module contract](../architecture/module-contract.md)

## Context

Cyber Engine must scale to a large team and a long life, in the class of Unreal
Engine. Engines of that size survive only when module boundaries are explicit,
enforced by tooling, and visible before code exists. Photon Renderer already
proved this model on the renderer side with a JSON module manifest, generated
contracts, and a layer checker.

Without a fixed structure, sub-engines accrete upward dependencies, editor
code leaks into shipping builds, and the renderer boundary erodes until the
two products cannot be versioned apart.

## Decision

1. **Sub-engines are static libraries with written contracts.** Each lives in
   `<domain>/cyber_<short>/` with `include/cyber/<short>/`, `src/`, `tests/`,
   and `docs/MODULE.md`; its target is `cyber::<short>` and its namespace is
   `cyber::<short>`, the same conventions as Photon.
2. **One manifest.** `engines/modules.json` declares every sub-engine and
   program: domain, layer, order, kind, status, dependencies, forbidden
   dependencies, invariants, non-goals, tests, budgets, and milestone. Folders,
   READMEs, contracts, and `engines/MODULES.md` are generated from it. CMake
   reads it directly to decide which modules to build.
3. **Downward-only graph across both products.** Engine orders start at 100;
   Photon's 0–99 sit underneath. Photon modules are registered in the manifest
   as reserved, external entries with a visibility.
4. **Folders exist before code.** A `planned` module has its folder and
   contract but no `CMakeLists.txt`. The architecture is navigable on day one.
5. **Tooling enforces the law.** `scripts/layer_check.py` fails on any
   violation; `scripts/check_structure.py` guards the layout.
6. **Initial roster.** 22 sub-engines: crash, config, localization, vfs,
   reflection, serialization, input, resource, world, physics, animation,
   audio, navigation, network, scripting, widgets, ai, render_bridge,
   gameplay, runtime (runtime domain); content_pipeline (developer); editor
   (editor). Plus four programs: launcher, crash reporter, cooker, editor.

## Consequences

### Positive

- Every boundary is reviewable as data before it is code.
- New engineers find any subsystem's contract in one predictable place.
- Engine and renderer share foundations without duplicating them.

### Negative

- Adding a module needs a manifest change and a regenerated index.
- Coarse modules (for example `cyber_world`) may need to split later; orders
  are spaced so insertion does not renumber the graph.

### Neutral

- The roster is a starting point. Each sub-engine's design note can split or
  merge modules through an ADR.

## Alternatives considered

| Alternative | Why not |
|---|---|
| One monolithic engine library | Unbounded coupling; no enforceable boundaries; slow incremental builds. |
| Unreal-style per-module build scripts discovered by globbing | Distributed source of truth; no single reviewable graph; requires a custom build tool. |
| Duplicate foundation modules in the engine | Two string, allocator, and math libraries in one process; constant conversions and drift. |
| Shared libraries per module | DLL boundary costs and ABI constraints for no benefit at this stage; static linking keeps LTO effective. |

## Follow-up

- M1 added the engine test runner (`tools/test`) and inserted
  `cyber_application` (ADR 0006). M2 adds the reflection code generator
  (`tools/reflect`).
- Each sub-engine writes its design note in `docs/design/` when its milestone
  starts.
