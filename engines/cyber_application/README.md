# cyber_application

**Status:** active · **Domain:** runtime · **Layer:** 5 · **Kind:** service · **Milestone:** M1 — UI kit and editor shell

Application layer: native windows and the message pump, window events with modifiers and click counts, cursors, mouse capture and warping, clipboard, DPI awareness, system font rasterization, and presenting CPU surfaces to windows.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/application/` — public headers. Self-contained; namespace `cyber::application`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

Built by `CMakeLists.txt` with `cyber_engine_add_module`; its tests are
registered with `cyber_engine_add_test` and run under `ctest`.
