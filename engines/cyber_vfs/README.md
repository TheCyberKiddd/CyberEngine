# cyber_vfs

**Status:** planned · **Domain:** runtime · **Layer:** 5 · **Kind:** service · **Milestone:** M2 — Engine services

Virtual file system: mount points, loose and packaged file sources, package archives with compression and encryption, and a prioritized asynchronous I/O scheduler.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/vfs/` — public headers. Self-contained; namespace `cyber::vfs`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
