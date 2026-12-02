# cyber_navigation

**Status:** planned · **Domain:** runtime · **Layer:** 8 · **Kind:** simulation · **Milestone:** M7 — Production

Navigation engine: navigation mesh generation and tiling, runtime rebuild, path queries, and crowd avoidance.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/navigation/` — public headers. Self-contained; namespace `cyber::navigation`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
