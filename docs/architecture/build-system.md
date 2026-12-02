# Build system

CMake 3.28+, Ninja, MSVC x64 (clang on Linux later). C++20, exceptions and RTTI
off in runtime code, warnings as errors.

## Files

| File | Responsibility |
|---|---|
| `CMakeLists.txt` | Order of inclusion, build metadata, manifest-driven module registration. |
| `cmake/CyberEngineOptions.cmake` | Shared options (Photon names), engine options, MSVC runtime pin. |
| `cmake/CyberEnginePhoton.cmake` | Locating, version-checking, and adding Photon (SOURCE or PACKAGE). |
| `cmake/CyberEngineCompiler.cmake` | `CE_*` configuration macros, exception/RTTI model, warning policy. |
| `cmake/CyberEnginePlatform.cmake` | Platform macros and 64-bit requirement. |
| `cmake/CyberEngineSanitizers.cmake` | ASan, UBSan, TSan. |
| `cmake/CyberEngineModule.cmake` | `cyber_engine_add_module`, `cyber_engine_add_test`, `cyber_engine_add_program`, registration. |
| `cmake/version_generated.h.in` | `<cyber/engine/version_generated.h>`. |

All helpers use the `cyber_engine_` prefix. CMake functions are global, and
Photon defines `cyber_add_module` and `cyber_add_test`; reusing those names
would silently replace Photon's build logic in SOURCE mode.

## Configuration macros

Always defined as `0` or `1`; test with `#if`.

| Macro | Meaning |
|---|---|
| `CE_DEBUG`, `CE_PROFILE`, `CE_RELEASE`, `CE_SHIPPING` | Build configuration (generator-expression based, multi-config safe). |
| `CE_WITH_EDITOR` | Editor build. |
| `CE_WITH_DEVELOPER` | Developer domain present. |
| `CE_PLATFORM_WINDOWS`, `CE_PLATFORM_LINUX`, `CE_PLATFORM_MACOS` | Target platform. |
| `CE_ASAN`, `CE_UBSAN`, `CE_TSAN` | Sanitizer instrumentation. |

Photon keeps its own `CG_*` macros. The engine defines them for engine code
exactly as Photon does, so Photon headers mean the same thing in both builds
(see [photon-boundary.md](photon-boundary.md)); engine code never tests them.

## Programs and tests

- `cyber_engine_add_program(... GUI ...)` builds a windowed program that keeps
  the standard `main(argc, argv)` entry point (`/ENTRY:mainCRTStartup`).
- `cyber_engine_add_test` links the engine test runner in `tools/test`, which
  the root build adds whenever `CYBER_ENGINE_BUILD_TESTS` is ON.

## Options

| Option | Default | Meaning |
|---|---|---|
| `CYBER_ENGINE_BUILD_EDITOR` | ON | Editor build. Forced OFF by `CYBER_SHIPPING`. Requires developer. |
| `CYBER_ENGINE_BUILD_DEVELOPER` | ON | Developer domain. Forced OFF by `CYBER_SHIPPING`. |
| `CYBER_ENGINE_BUILD_PROGRAMS` | ON | Programs in `programs/`. |
| `CYBER_ENGINE_BUILD_TESTS` | ON | Engine tests. |
| `CYBER_ENGINE_PHOTON_MODE` | SOURCE | SOURCE or PACKAGE. |
| `CYBER_ENGINE_PHOTON_SOURCE_DIR` | empty | Explicit Photon tree; empty uses the search order. |
| `CYBER_ENGINE_PHOTON_BUILD_PLUGINS` | ON | Build Photon renderer plugins. |
| `CYBER_ENGINE_PHOTON_BUILD_TESTS` | OFF | Build Photon's tests inside the engine build. |
| `CYBER_ENGINE_PHOTON_BUILD_SAMPLES` | OFF | Build Photon's samples inside the engine build. |

Shared with Photon: `CYBER_SHIPPING`, `CYBER_WARNINGS_AS_ERRORS`,
`CYBER_NO_EXCEPTIONS`, `CYBER_NO_RTTI`, `CYBER_MSVC_STATIC_RUNTIME`,
`CYBER_ENABLE_ASAN`, `CYBER_ENABLE_UBSAN`, `CYBER_ENABLE_TSAN`.

## Registration

`cyber_engine_add_registered_modules()` reads `engines/modules.json` with
`string(JSON)` and adds, in manifest order, every module and program whose
status is not `planned` and whose domain is enabled. The manifest is a
configure dependency, so editing it re-runs CMake.
