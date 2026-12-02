# cyber_scripting

**Status:** active · **Domain:** runtime · **Layer:** 8 · **Kind:** simulation · **Milestone:** M7 — Production

Scripting engine: embedded CPython (ADR 0022), the cyber Python package and its node library, Python-to-graph translation for Flow, Flow files and the Flow runtime behind FlowHost; later hot reload and sandboxing.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/scripting/` — public headers. Self-contained; namespace `cyber::scripting`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.
- `python/cyber/` — the `cyber` Python package games import: the node
  library (`library.py`), the node registry (`nodes.py`), the runtime
  (`runtime.py`), Flow tooling (`flow/`) and its tests (`tests/`, run inside
  the engine by `scripting_python`).

## Python

CPython 3.14 is embedded (ADR 0022), found on the build machine by CMake
(`CYBER_ENGINE_PYTHON_ROOT` picks another install). Programs that run Python
call `cyber_engine_deploy_python(<target>)`, which places `python314.dll`,
`python314.zip` (the standard library, packed by
`tools/python/make_stdlib_zip.py`), `python/cyber` and the PSF license next to
the program on every build.
