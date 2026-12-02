# cyber_network

**Status:** planned · **Domain:** runtime · **Layer:** 8 · **Kind:** simulation · **Milestone:** M7 — Production

Network engine: transport, connections, reliability, reflected-property replication, remote procedure calls, relevancy, and client prediction support.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/network/` — public headers. Self-contained; namespace `cyber::network`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
