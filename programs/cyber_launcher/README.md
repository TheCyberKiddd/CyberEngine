# cyber_launcher

**Status:** planned · **Domain:** runtime · **Milestone:** M6 — Playable runtime

The game executable. Hosts cyber_runtime, owns the OS window and main(), and is the binary that ships.

## Links

`cyber_runtime`

## Layout

- `src/` — the program's entry point and program-only code.

Programs are thin. Logic that another program or a test could reuse belongs in
a sub-engine, not here.
