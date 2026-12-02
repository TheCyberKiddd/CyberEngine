# Contributing to Cyber Engine

## Before you change code

1. Read the sub-engine's contract in `<domain>/<module>/docs/MODULE.md`.
2. Read [docs/architecture/overview.md](docs/architecture/overview.md) and
   [docs/architecture/module-contract.md](docs/architecture/module-contract.md).
3. If the change affects a public interface, a module boundary, or the Photon
   boundary, write an ADR in `docs/adr/` first.
4. If the change starts a milestone for a sub-engine, write its design note in
   `docs/design/` before the implementation.

## Rules

- `engines/modules.json` is the module graph. Add or change a module there
  first, then run `scripts/scaffold_modules.py`.
- Dependencies point downward. Runtime code never depends on developer or
  editor code. Do not include another module's `src/`.
- Photon Renderer is reached only through `cybergraphics_api` and
  `cyber_render_bridge`. Never include a Photon renderer-internal header.
- Foundation types come from Photon's `cyber_core`, `cyber_math`, and
  `cyber_memory`. Do not create a second string, container, allocator, math,
  logging, or assertion library.
- Public headers compile on their own and live under
  `<domain>/<module>/include/cyber/<short>/`.
- Runtime modules compile with exceptions and RTTI disabled. Use
  `cyber::core::Result` for recoverable errors and assertions for programmer
  errors.
- No global mutable state outside documented engine services. Pass contexts
  explicitly.
- No third-party libraries, ever ([ADR 0004](docs/adr/0004-third-party-policy.md)).
  Only the C++ standard library, OS APIs, and Photon. If something is needed,
  build it.
- Every change builds and passes the tests.

## Review checklist

- [ ] `py -3 scripts/check_structure.py` passes.
- [ ] `py -3 scripts/layer_check.py` passes.
- [ ] `cmake --build --preset debug` succeeds with warnings as errors.
- [ ] `cmake --build --preset game-debug` succeeds (no editor or developer leakage).
- [ ] `ctest --preset debug` passes.
- [ ] New public headers are reflected in the module contract.
- [ ] An ADR or design note exists for architectural decisions.
- [ ] `CHANGELOG.md` is updated for user-visible changes.

## Formatting

The canonical style is `.clang-format`, identical to Photon Renderer's. Naming
and ownership rules are in [docs/coding-standard.md](docs/coding-standard.md).

## Documentation

- `docs/architecture/` — how the engine is put together.
- `docs/adr/` — lasting decisions.
- `docs/design/` — one note per sub-engine milestone, written before code.

## License

By contributing, you agree that your contribution is owned by Cyber Labs under
the terms in `LICENSE`.
