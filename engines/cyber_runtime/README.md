# cyber_runtime

**Status:** planned · **Domain:** runtime · **Layer:** 11 · **Kind:** framework · **Milestone:** M6 — Playable runtime

The engine itself: start-up and shutdown ordering of every sub-engine, the main loop and frame pipeline, fixed and variable time steps, the game-to-render thread hand-off, and application lifecycle (focus, suspend, resume).

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/runtime/` — public headers. Self-contained; namespace `cyber::runtime`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
