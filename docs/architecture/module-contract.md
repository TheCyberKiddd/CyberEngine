# Module contract

Every sub-engine obeys the same contract. Its specific purpose, dependencies,
invariants, non-goals, tests, and budgets are in its own `docs/MODULE.md`,
generated from [`engines/modules.json`](../../engines/modules.json) and then
extended by hand as design detail accumulates.

## Shape

```text
<domain-folder>/cyber_<short>/
├── CMakeLists.txt          added when the status leaves "planned"
├── README.md
├── docs/MODULE.md          the binding contract
├── include/cyber/<short>/  public headers
├── src/                    private implementation
└── tests/                  unit tests
```

- Target: `cyber_<short>`, alias `cyber::<short>`, static library.
- Namespace: `cyber::<short>`.
- Include form: `#include <cyber/<short>/header.h>`.

## Dependency law

1. **Downward only.** A module may depend only on a module with a lower
   `order`. Engine orders start at 100; 0–99 belong to Photon Renderer.
2. **Domains.** `runtime` may depend on `runtime`; `developer` on `runtime`
   and `developer`; `editor` on all three. Nothing depends on `editor`.
3. **Photon visibility.** Each Photon module has a visibility:

   | Visibility | Meaning | Modules |
   |---|---|---|
   | runtime | Any engine domain may link it. | core, math, memory, platform, perf, jobs, plugin_host, and the `cybergraphics_api` contract |
   | developer | Developer and editor domains only. | assets, shaders |
   | internal | Never linked by the engine. | stability, rhi, scene, renderer, ui, capture, graphics, software |

4. **No private access.** No module includes another module's `src/`.
5. **Reserved names.** No engine module may reuse a Photon module name or
   include root (`cyber/core/`, `cyber/ui/`, …), or the generated root
   `cyber/engine/`.
6. **Declared means used.** CMake `DEPENDS`/`PRIVATE_DEPS`, `target_link_libraries`,
   and `#include` lines must match the manifest.

`scripts/layer_check.py` enforces all six rules.

## Status lifecycle

| Status | Meaning | CMake |
|---|---|---|
| planned | Contract written; no code. | No `CMakeLists.txt` allowed. |
| scaffolded | Target exists; implementation starting. | Required; built. |
| active | Under development with tests. | Built. |
| stable | Public API frozen within the major version. | Built. |
| deprecated | Scheduled for removal; no new users. | Built. |

## Adding a sub-engine

1. Add the entry to `engines/modules.json` with every required field.
2. `py -3 scripts/layer_check.py` must pass.
3. `py -3 scripts/scaffold_modules.py` creates the folder, README, and contract.
4. When the milestone starts: write the design note, add `CMakeLists.txt` using
   `cyber_engine_add_module`, and change the status to `scaffolded`.

## Public header rules

- Self-contained: each public header compiles on its own.
- No backend, platform SDK, or third-party type appears in a public header.
- No `using namespace` at namespace scope.
- Engine configuration macros are tested with `#if CE_X`, never `#ifdef`.
