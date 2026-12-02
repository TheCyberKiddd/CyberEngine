# cyber_reflection

**Status:** planned · **Domain:** runtime · **Layer:** 5 · **Kind:** service · **Milestone:** M2 — Engine services

Run-time type information without C++ RTTI: type registry, classes, structs, enums, properties, functions, and metadata, produced by the reflection code generator in tools/reflect.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/reflection/` — public headers. Self-contained; namespace `cyber::reflection`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
