# cyber_gameplay

**Status:** planned · **Domain:** runtime · **Layer:** 10 · **Kind:** framework · **Milestone:** M6 — Playable runtime

Gameplay framework: game rules and state, players and controllers, possessable characters, cameras, gameplay tags, and save games.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/gameplay/` — public headers. Self-contained; namespace `cyber::gameplay`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
