# cyber_localization

**Status:** planned · **Domain:** runtime · **Layer:** 5 · **Kind:** service · **Milestone:** M2 — Engine services

Localized text: string tables, culture selection, plural and gender rules, number/date formatting, and text gathering hooks for the content pipeline.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/localization/` — public headers. Self-contained; namespace `cyber::localization`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
