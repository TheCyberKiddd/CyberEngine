include_guard(GLOBAL)

# ---------------------------------------------------------------------------
# Photon Renderer integration
#
# Implements both integration modes defined by Photon's integration contract
# (docs/architecture/integration.md in the Photon repository):
#
#   SOURCE   add_subdirectory() of a Photon source tree
#   PACKAGE  find_package(CyberGraphics CONFIG) against an installed SDK
#
# Both modes produce the same cyber::* targets. The minimum version and the
# reserved module list come from engines/modules.json, the single source of
# truth for the module graph.
#
# SOURCE-mode search order (first match wins):
#   1. CYBER_ENGINE_PHOTON_SOURCE_DIR, when set explicitly
#   2. the PHOTON_RENDERER_DIR environment variable
#   3. external/PhotonRenderer        (in-tree; the submodule location)
#   4. ../PhotonRenderer              (side-by-side checkout)
# ---------------------------------------------------------------------------

# Photon targets every engine build requires, in both modes.
set(CYBER_ENGINE_PHOTON_REQUIRED_TARGETS
    cyber::graphics_api
    cyber::core
    cyber::math
    cyber::memory
    cyber::platform
    cyber::perf
    cyber::jobs
)

function(_cyber_engine_photon_read_manifest out_min_version)
    file(READ "${PROJECT_SOURCE_DIR}/engines/modules.json" manifest)
    string(JSON min_version ERROR_VARIABLE json_error GET "${manifest}" external minimum_version)
    if(json_error)
        message(FATAL_ERROR "Cyber Engine: engines/modules.json has no external.minimum_version (${json_error})")
    endif()
    set(${out_min_version} "${min_version}" PARENT_SCOPE)
endfunction()

function(_cyber_engine_photon_locate out_dir)
    set(candidates "")
    if(CYBER_ENGINE_PHOTON_SOURCE_DIR)
        list(APPEND candidates "${CYBER_ENGINE_PHOTON_SOURCE_DIR}")
    else()
        if(DEFINED ENV{PHOTON_RENDERER_DIR} AND NOT "$ENV{PHOTON_RENDERER_DIR}" STREQUAL "")
            file(TO_CMAKE_PATH "$ENV{PHOTON_RENDERER_DIR}" env_dir)
            list(APPEND candidates "${env_dir}")
        endif()
        list(APPEND candidates
            "${PROJECT_SOURCE_DIR}/external/PhotonRenderer"
            "${PROJECT_SOURCE_DIR}/../PhotonRenderer"
        )
    endif()

    foreach(candidate IN LISTS candidates)
        get_filename_component(candidate "${candidate}" ABSOLUTE)
        if(EXISTS "${candidate}/CMakeLists.txt")
            file(READ "${candidate}/CMakeLists.txt" root_cmake)
            if(root_cmake MATCHES "project\\([ \t\r\n]*CyberGraphics[ \t\r\n]")
                set(${out_dir} "${candidate}" PARENT_SCOPE)
                return()
            endif()
            if(CYBER_ENGINE_PHOTON_SOURCE_DIR)
                message(FATAL_ERROR
                    "Cyber Engine: ${candidate} is not a Photon Renderer source tree "
                    "(its CMakeLists.txt does not declare project(CyberGraphics)).")
            endif()
        elseif(CYBER_ENGINE_PHOTON_SOURCE_DIR)
            message(FATAL_ERROR
                "Cyber Engine: CYBER_ENGINE_PHOTON_SOURCE_DIR=${candidate} has no CMakeLists.txt.")
        endif()
    endforeach()

    list(JOIN candidates "\n    " searched)
    message(FATAL_ERROR
        "Cyber Engine: Photon Renderer source tree not found. Searched:\n    ${searched}\n"
        "Place Photon at external/PhotonRenderer, set PHOTON_RENDERER_DIR, pass "
        "-DCYBER_ENGINE_PHOTON_SOURCE_DIR=<path>, or use -DCYBER_ENGINE_PHOTON_MODE=PACKAGE.")
endfunction()

function(_cyber_engine_photon_source_version dir out_version)
    file(READ "${dir}/CMakeLists.txt" root_cmake)
    if(root_cmake MATCHES "project\\([ \t\r\n]*CyberGraphics[^)]*VERSION[ \t\r\n]+([0-9]+\\.[0-9]+\\.[0-9]+)")
        set(${out_version} "${CMAKE_MATCH_1}" PARENT_SCOPE)
    else()
        message(FATAL_ERROR "Cyber Engine: cannot read the Photon version from ${dir}/CMakeLists.txt")
    endif()
endfunction()

function(cyber_engine_resolve_photon)
    _cyber_engine_photon_read_manifest(min_version)

    if(CYBER_ENGINE_PHOTON_MODE STREQUAL "SOURCE")
        _cyber_engine_photon_locate(photon_dir)
        _cyber_engine_photon_source_version("${photon_dir}" photon_version)
        if(photon_version VERSION_LESS min_version)
            message(FATAL_ERROR
                "Cyber Engine: Photon Renderer ${photon_version} at ${photon_dir} is older "
                "than the required ${min_version}.")
        endif()

        # Photon's documented parent-project settings. Its tests, samples,
        # tools, and install rules are the renderer repository's concern, not
        # part of an engine build.
        set(CYBER_BUILD_TESTS ${CYBER_ENGINE_PHOTON_BUILD_TESTS} CACHE BOOL "Photon: build tests" FORCE)
        set(CYBER_BUILD_SAMPLES ${CYBER_ENGINE_PHOTON_BUILD_SAMPLES} CACHE BOOL "Photon: build samples" FORCE)
        set(CYBER_BUILD_PLUGINS ${CYBER_ENGINE_PHOTON_BUILD_PLUGINS} CACHE BOOL "Photon: build renderer plugins" FORCE)
        set(CYBER_BUILD_TOOLS OFF CACHE BOOL "Photon: build developer tools" FORCE)
        set(CYBER_INSTALL OFF CACHE BOOL "Photon: generate install rules" FORCE)

        # EXCLUDE_FROM_ALL: only Photon targets the engine actually links (or
        # explicitly depends on, such as plugins) are built.
        add_subdirectory("${photon_dir}" "${CMAKE_BINARY_DIR}/photon" EXCLUDE_FROM_ALL)
        set(origin "source ${photon_dir}")

    elseif(CYBER_ENGINE_PHOTON_MODE STREQUAL "PACKAGE")
        find_package(CyberGraphics ${min_version} CONFIG REQUIRED)
        set(photon_version "${CyberGraphics_VERSION}")
        set(origin "package ${CyberGraphics_DIR}")

    else()
        message(FATAL_ERROR
            "Cyber Engine: CYBER_ENGINE_PHOTON_MODE must be SOURCE or PACKAGE, "
            "got '${CYBER_ENGINE_PHOTON_MODE}'.")
    endif()

    foreach(target IN LISTS CYBER_ENGINE_PHOTON_REQUIRED_TARGETS)
        if(NOT TARGET ${target})
            message(FATAL_ERROR
                "Cyber Engine: Photon Renderer (${origin}) does not provide required target ${target}.")
        endif()
    endforeach()

    set(CYBER_ENGINE_PHOTON_VERSION "${photon_version}" CACHE INTERNAL "Resolved Photon Renderer version")
    set(CYBER_ENGINE_PHOTON_ORIGIN "${origin}" CACHE INTERNAL "Resolved Photon Renderer origin")
    message(STATUS "Cyber Engine: Photon Renderer ${photon_version} (${origin})")
endfunction()
