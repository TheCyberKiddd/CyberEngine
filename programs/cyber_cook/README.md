# cyber_cook

**Status:** planned · **Domain:** developer · **Milestone:** M7 — Production

Command-line content cooker for build machines. Drives cyber_content_pipeline without the editor.

## Links

`cyber_content_pipeline`

## Layout

- `src/` — the program's entry point and program-only code.

Programs are thin. Logic that another program or a test could reuse belongs in
a sub-engine, not here.
