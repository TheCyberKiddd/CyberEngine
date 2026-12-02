# cyber_crash_reporter

**Status:** planned · **Domain:** runtime · **Milestone:** M2 — Engine services

Out-of-process crash reporter launched by cyber_crash. Collects the minidump and context, asks for user consent, and submits the report. Ships with the game.

## Links

`cyber_core`, `cyber_platform`

## Layout

- `src/` — the program's entry point and program-only code.

Programs are thin. Logic that another program or a test could reuse belongs in
a sub-engine, not here.
