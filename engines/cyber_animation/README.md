# cyber_animation

**Status:** planned · **Domain:** runtime · **Layer:** 8 · **Kind:** simulation · **Milestone:** M5 — Simulation

Animation engine: skeletons, clip sampling and compression, blend trees, state machines, IK, root motion, and animation events.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/animation/` — public headers. Self-contained; namespace `cyber::animation`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
