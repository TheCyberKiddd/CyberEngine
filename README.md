# Cyber Engine

Cyber Engine is a game engine built from independent sub-engines (crash,
configuration, resources, world, physics, animation, audio, networking, and
more) on top of [Photon Renderer](#photon-renderer), Cyber Labs' own renderer.

**Status:** milestone M1 (UI kit and editor shell) in progress. M0 (structure)
is complete. Built so far:

- `cyber_application`: native windows, input, cursors, mouse capture and
  warping, clipboard, DPI awareness, system fonts, presenting.
- `cyber_widgets`: the UI kit, including a retained widget tree, layout,
  routing, animation, a CPU draw-list rasterizer, and Blender-style controls
  (drag-to-edit number fields, text fields, panels, tree view, menus, tabs,
  resizable areas).
- `cyber_editor` and `CyberEditor`: the editor shell, with Layout, Modeling and
  Overview workspaces, a 3D Viewport (a placeholder until Photon is connected),
  an Outliner, and Properties. The default look is Ember (the Cyber Engine
  palette, fully animated); Classic is the Blender palette.

The engine uses no third-party libraries ([ADR 0004](docs/adr/0004-third-party-policy.md)).

## Repository layout

```text
CyberEngine/
├── engines/            Runtime sub-engines. Ship inside games.
│   ├── modules.json    The module graph: single source of truth.
│   └── MODULES.md      Generated index of every sub-engine and program.
├── developer/          Developer-domain modules (content pipeline). Never ship.
├── editor/             Editor-domain modules. Built only for editor builds.
├── programs/           Executables: launcher, crash reporter, cooker, editor.
├── external/           First-party repositories consumed by the engine (Photon).
├── third_party/        Vendored third-party libraries, each with its license.
├── content/            Engine content shipped with every project.
├── config/             Base configuration layers.
├── templates/          New-project templates.
├── samples/            Engine samples.
├── tests/              Cross-module integration, stress, and benchmark tests.
├── tools/              Build-time tools (test runner, reflection generator).
├── scripts/            Repository checks and scaffolding.
├── cmake/              Build policy and module helpers.
└── docs/               Architecture, ADRs, coding standard.
```

Every sub-engine has the same shape and a binding contract:

```text
engines/cyber_<name>/
├── README.md
├── docs/MODULE.md          purpose, dependencies, invariants, non-goals, budgets
├── include/cyber/<name>/   public headers (namespace cyber::<name>)
├── src/                    private implementation
└── tests/                  unit tests
```

## Photon Renderer

Photon lives in its own repository and is consumed through its integration
contract, either from source or as an installed package. The engine owns the
window, the main loop, and the game; Photon owns the GPU device and everything
that renders. The engine reaches Photon only through the stable
`cybergraphics_api` C ABI, via `cyber_render_bridge`. See
[docs/architecture/photon-boundary.md](docs/architecture/photon-boundary.md).

In source mode the build looks for Photon in this order:

1. `-DCYBER_ENGINE_PHOTON_SOURCE_DIR=<path>`
2. the `PHOTON_RENDERER_DIR` environment variable
3. `external/PhotonRenderer`
4. `../PhotonRenderer` (side-by-side checkout)

## Building

Requirements: Visual Studio 2022 with the Desktop C++ workload (MSVC x64),
CMake 3.28+, Ninja, and Python 3 for the repository checks.

From a Visual Studio x64 developer shell:

```powershell
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Run the editor, or render one frame headless to an image:

```powershell
.\build\debug\programs\cyber_editor_app\CyberEditor.exe
```

```powershell
.\build\debug\programs\cyber_editor_app\CyberEditor.exe --capture frame.bmp --size 1600x900
```

| Preset | Build | Domains |
|---|---|---|
| `debug`, `release`, `profile` | Editor build | runtime, developer, editor |
| `game-debug`, `game-profile` | Game build | runtime |
| `shipping` | Shipping game build, LTO, no tests | runtime |
| `debug-asan` | Editor build with AddressSanitizer | runtime, developer, editor |

## Repository checks

```powershell
py -3 scripts/check_structure.py
py -3 scripts/layer_check.py
py -3 scripts/scaffold_modules.py
```

`scaffold_modules.py` regenerates `engines/MODULES.md` and creates folders for
new manifest entries without touching existing contracts.

## Documentation

- [Architecture overview](docs/architecture/overview.md)
- [Module contract](docs/architecture/module-contract.md)
- [Photon boundary](docs/architecture/photon-boundary.md)
- [Build system](docs/architecture/build-system.md)
- [Architecture decision records](docs/adr/README.md)
- [Sub-engine index](engines/MODULES.md)

## License

See [LICENSE](LICENSE). Third-party components are listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
