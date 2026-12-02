# cyber_widgets

**Status:** active · **Domain:** runtime · **Layer:** 8 · **Kind:** framework · **Milestone:** M1 — UI kit and editor shell

The UI kit: retained widget tree, layout, event routing, focus and mouse capture, popups, tooltips, animation, theme, text, backend-neutral draw lists with a CPU rasterizer, and the controls and screen layout used by the editor and games.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/widgets/` — public headers. Self-contained; namespace `cyber::widgets`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

Built by `CMakeLists.txt` with `cyber_engine_add_module`; its tests are
registered with `cyber_engine_add_test` and run under `ctest`.
