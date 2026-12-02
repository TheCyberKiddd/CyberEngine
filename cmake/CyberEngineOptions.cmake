include_guard(GLOBAL)

# ---------------------------------------------------------------------------
# Shared options
#
# These names are deliberately identical to Photon Renderer's. When Photon is
# built from source inside the engine build, one cache entry drives both
# projects, so the engine and the renderer can never disagree on the runtime
# library, exception model, RTTI, sanitizers, or shipping state.
# ---------------------------------------------------------------------------
option(CYBER_SHIPPING "Build a shipping configuration" OFF)
option(CYBER_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(CYBER_ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(CYBER_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(CYBER_ENABLE_TSAN "Enable ThreadSanitizer" OFF)
option(CYBER_NO_EXCEPTIONS "Disable C++ exceptions in runtime modules" ON)
option(CYBER_NO_RTTI "Disable RTTI in runtime modules" ON)
option(CYBER_MSVC_STATIC_RUNTIME "Link the MSVC runtime statically" OFF)

# The MSVC runtime is pinned here, before Photon is added, so Photon inherits
# this value instead of choosing its own. The host, engine modules, and
# renderer plugins must all agree on /MD or /MT.
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    if(CYBER_MSVC_STATIC_RUNTIME)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    else()
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    endif()
endif()

# ---------------------------------------------------------------------------
# Engine options
# ---------------------------------------------------------------------------
option(CYBER_ENGINE_BUILD_TESTS "Build the engine test suite" ON)
option(CYBER_ENGINE_BUILD_PROGRAMS "Build engine programs (launcher, crash reporter, cooker, editor)" ON)
option(CYBER_ENGINE_BUILD_DEVELOPER "Build developer-domain modules (content pipeline, automation)" ON)
option(CYBER_ENGINE_BUILD_EDITOR "Build the editor domain; makes this an editor build (CE_WITH_EDITOR=1)" ON)

# Shipping builds are game builds. Developer and editor code never ships, so
# shipping forces both domains off regardless of what the cache says.
if(CYBER_SHIPPING)
    if(CYBER_ENGINE_BUILD_EDITOR OR CYBER_ENGINE_BUILD_DEVELOPER)
        message(STATUS "Cyber Engine: shipping build, developer and editor domains disabled")
    endif()
    set(CYBER_ENGINE_BUILD_EDITOR OFF CACHE BOOL "" FORCE)
    set(CYBER_ENGINE_BUILD_DEVELOPER OFF CACHE BOOL "" FORCE)
endif()

if(CYBER_ENGINE_BUILD_EDITOR AND NOT CYBER_ENGINE_BUILD_DEVELOPER)
    message(FATAL_ERROR
        "CYBER_ENGINE_BUILD_EDITOR requires CYBER_ENGINE_BUILD_DEVELOPER: "
        "the editor depends on the content pipeline.")
endif()

# ---------------------------------------------------------------------------
# Photon Renderer integration (see cmake/CyberEnginePhoton.cmake)
# ---------------------------------------------------------------------------
set(CYBER_ENGINE_PHOTON_MODE "SOURCE" CACHE STRING
    "How Photon Renderer is consumed: SOURCE (add_subdirectory) or PACKAGE (find_package)")
set_property(CACHE CYBER_ENGINE_PHOTON_MODE PROPERTY STRINGS SOURCE PACKAGE)

set(CYBER_ENGINE_PHOTON_SOURCE_DIR "" CACHE PATH
    "Photon Renderer source tree for SOURCE mode. Empty selects the default search order.")

option(CYBER_ENGINE_PHOTON_BUILD_PLUGINS "Build Photon's renderer plugins (required by the render bridge)" ON)
option(CYBER_ENGINE_PHOTON_BUILD_TESTS "Build Photon's own test suite inside the engine build" OFF)
option(CYBER_ENGINE_PHOTON_BUILD_SAMPLES "Build Photon's samples inside the engine build" OFF)
