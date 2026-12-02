# cyber_resource

**Status:** planned · **Domain:** runtime · **Layer:** 6 · **Kind:** content · **Milestone:** M3 — Content and world

Resource engine. Authority for asset identity, the asset registry, asynchronous loading and unloading, reference-counted handles, dependency graphs, streaming priorities and memory budgets, and hot reload of cooked content.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/resource/` — public headers. Self-contained; namespace `cyber::resource`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
