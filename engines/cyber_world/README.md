# cyber_world

**Status:** planned · **Domain:** runtime · **Layer:** 7 · **Kind:** simulation · **Milestone:** M3 — Content and world

World engine: entity-component storage, systems and tick groups, transform hierarchy, levels, and spatially partitioned world streaming.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/world/` — public headers. Self-contained; namespace `cyber::world`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
