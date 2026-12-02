# cyber_editor_app

**Status:** active · **Domain:** editor · **Milestone:** M1 — UI kit and editor shell

The Cyber Editor executable. Owns the window and main loop until cyber_runtime exists.

## Command line

| Option | What it does |
|---|---|
| *(none)* | The interactive editor. |
| `<project.cyber or project folder>` | The interactive editor with that project open (ADR 0021). A double-clicked `.cyber` file arrives this way: a project file, a project link, or any `.cyber` inside a project. |
| `--capture <file.bmp> [--size WxH] [--scale S] [--theme ember|classic] [--preferences] [--dialog new\|open\|save-changes]` | Renders the settled editor headless (waits for the viewport to converge), with the default preferences; `--preferences` opens the Preferences window first, `--dialog` one of the project dialogs. |
| `--benchmark [--size WxH]` | Times layout, paint, and rasterization of the UI, headless. |
| `--gpu-benchmark [--size WxH] [--frame-rate N] [--quality low..cinematic\|auto]` | Times the renderer on the default scene (Cinematic unless `--quality` says otherwise), by stage, headless: the camera orbiting, then still, with each phase's worst frame. |

## Installing

`scripts/install.ps1` builds Release outside the repository and installs the
editor for the current user under `%LOCALAPPDATA%\Programs\Cyber Labs\Cyber
Engine` with a "Cyber Engine" Start menu entry, and registers `.cyber` files
for the current user so a double-click opens them in the editor. `-Uninstall`
removes all three.

## Links

`cyber_application`, `cyber_widgets`, `cyber_editor`

## Layout

- `src/` — the program's entry point and program-only code.

Programs are thin. Logic that another program or a test could reuse belongs in
a sub-engine, not here.
