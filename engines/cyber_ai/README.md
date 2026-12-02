# cyber_ai

**Status:** planned · **Domain:** runtime · **Layer:** 9 · **Kind:** simulation · **Milestone:** M7 — Production

AI engine: behaviour trees, blackboards, perception, and environment queries.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/ai/` — public headers. Self-contained; namespace `cyber::ai`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
