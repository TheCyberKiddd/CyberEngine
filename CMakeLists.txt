cmake_minimum_required(VERSION 3.28)

project(CyberEngine
    VERSION 0.1.0
    DESCRIPTION "Cyber Engine"
    LANGUAGES C CXX
)

if(NOT PROJECT_IS_TOP_LEVEL)
    message(FATAL_ERROR
        "Cyber Engine is the top-level product and is not consumed with add_subdirectory(). "
        "Games build against the engine through programs/ and project templates.")
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "In-source builds are not supported. Use a preset: cmake --preset debug")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Order matters:
#   1. Options, including the MSVC runtime that Photon must share.
#   2. Photon Renderer, before any engine-wide definitions or flags exist, so
#      none of them leak into the renderer's build.
#   3. Engine compiler policy, platform, sanitizers, and module helpers.
include(CyberEngineOptions)
include(CyberEnginePhoton)
cyber_engine_resolve_photon()

include(CyberEngineCompiler)
include(CyberEnginePlatform)
include(CyberEngineSanitizers)
include(CyberEngineModule)

# ---------------------------------------------------------------------------
# Build metadata
#
# cyber::engine_build carries the generated include root <cyber/engine/...>.
# Every engine module and program links it.
# ---------------------------------------------------------------------------
set(CYBER_ENGINE_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/include")
configure_file(
    cmake/version_generated.h.in
    "${CYBER_ENGINE_GENERATED_INCLUDE_DIR}/cyber/engine/version_generated.h"
    @ONLY
)

add_library(cyber_engine_build INTERFACE)
add_library(cyber::engine_build ALIAS cyber_engine_build)
target_include_directories(cyber_engine_build INTERFACE
    $<BUILD_INTERFACE:${CYBER_ENGINE_GENERATED_INCLUDE_DIR}>
)

if(CYBER_ENGINE_BUILD_TESTS)
    enable_testing()
    # The engine test runner (target cyber_engine_test) must exist before any
    # module registers tests.
    add_subdirectory(tools/test)
endif()

# ---------------------------------------------------------------------------
# Sub-engines and programs
#
# Driven entirely by engines/modules.json. A module or program is built once
# its status moves past "planned"; there is no second list to maintain here.
# ---------------------------------------------------------------------------
cyber_engine_add_registered_modules()

message(STATUS "Cyber Engine ${PROJECT_VERSION}: ${CYBER_ENGINE_PLATFORM_NAME}, "
    "editor=${CYBER_ENGINE_BUILD_EDITOR}, developer=${CYBER_ENGINE_BUILD_DEVELOPER}, "
    "shipping=${CYBER_SHIPPING}")
