# cyber_content_pipeline

**Status:** planned · **Domain:** developer · **Layer:** 12 · **Kind:** developer · **Milestone:** M7 — Production

Content pipeline: source import, derived-data cache, per-platform cooking, shader compilation for cooked content, and package building. Uses Photon cyber_assets for format decoding.

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/content_pipeline/` — public headers. Self-contained; namespace `cyber::content_pipeline`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

The folder exists before its CMake target so the architecture is navigable.
`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the
sub-engine's milestone starts.
