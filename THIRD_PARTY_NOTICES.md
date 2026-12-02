# Third-party notices

Cyber Engine contains no third-party source code, and by policy never will
([ADR 0004](docs/adr/0004-third-party-policy.md)), with one exception.

## CPython (the one exception, ADR 0022)

- **What:** the Python 3.14 interpreter (`python314.dll`) and its standard
  library (`python314.zip`), embedded by `cyber_scripting` to run Flow.
- **Where from:** the Python SDK installed on the build machine; nothing is
  stored in this repository.
- **License:** the Python Software Foundation License, shipped as
  `python/PYTHON_LICENSE.txt` next to every program that embeds it.

## First-party dependencies

- Photon Renderer (Cyber Labs) — renderer and foundation modules. Licensed
  under the Cyber License; see its own `LICENSE`.

## Operating system APIs (not redistributed)

- Windows SDK — Win32 (windows, input, clipboard), GDI (system font
  rasterization, presenting), DWM (window appearance).

## Tooling (not shipped, not linked)

- CMake, Ninja, MSVC — building.
- Python 3 — repository checks.
