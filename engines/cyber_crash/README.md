# cyber_crash

**Status:** planned · **Domain:** runtime · **Layer:** 5 · **Kind:** service · **Milestone:** M2 — Engine services

Crash engine. Sole owner of process-wide crash capture: unhandled exceptions, signals, pure-virtual and invalid-parameter handlers, fatal asserts, out-of-memory, and hangs. Writes minidumps and a crash context (build, breadcrumbs, recent log, registered providers) and hands off to the out-of-process crash reporter.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/crash/` — public headers. Self-contained; namespace `cyber::crash`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
