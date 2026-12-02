# cyber_serialization

**Status:** active · **Domain:** runtime · **Layer:** 5 · **Kind:** service · **Milestone:** M2 — Engine services

Archives and formats: Cyber Text, the text format of every .cyber file (ADR 0021), and later versioned binary and text serialization driven by reflection, schema evolution, object references, and deltas for networking and undo.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/serialization/` — public headers. Self-contained; namespace `cyber::serialization`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
