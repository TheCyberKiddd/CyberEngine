include_guard(GLOBAL)

# ---------------------------------------------------------------------------
# Build configuration macros
#
# Every macro is always defined as 0 or 1 so code uses `#if CE_X`, never
# `#ifdef CE_X`, and a misspelled macro is caught by -Wundef / C4668.
# Generator expressions keep this correct for multi-config generators.
# ---------------------------------------------------------------------------
if(CYBER_SHIPPING)
    add_compile_definitions(CE_SHIPPING=1 CE_DEBUG=0 CE_PROFILE=0 CE_RELEASE=0)
else()
    add_compile_definitions(
        CE_SHIPPING=0
        CE_DEBUG=$<IF:$<CONFIG:Debug>,1,0>
        CE_PROFILE=$<IF:$<CONFIG:RelWithDebInfo>,1,0>
        CE_RELEASE=$<IF:$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>,1,0>
    )
endif()

if(CYBER_ENGINE_BUILD_EDITOR)
    add_compile_definitions(CE_WITH_EDITOR=1)
else()
    add_compile_definitions(CE_WITH_EDITOR=0)
endif()

if(CYBER_ENGINE_BUILD_DEVELOPER)
    add_compile_definitions(CE_WITH_DEVELOPER=1)
else()
    add_compile_definitions(CE_WITH_DEVELOPER=0)
endif()

# ---------------------------------------------------------------------------
# Photon header consistency
#
# Photon's public headers branch on CG_SHIPPING, CG_DEBUG, CG_PLATFORM_* and
# CG_ASAN/UBSAN/TSAN, but Photon defines them only in its own directory scope.
# Engine code includes those headers, so the engine must define them exactly
# as Photon does (presence-based, same conditions); otherwise one header would
# compile with different meanings in the two projects. Engine code itself
# never tests CG_* macros.
# ---------------------------------------------------------------------------
if(CYBER_SHIPPING)
    add_compile_definitions(CG_SHIPPING=1)
elseif(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_definitions(CG_DEBUG=1)
elseif(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    add_compile_definitions(CG_PROFILE=1)
else()
    add_compile_definitions(CG_RELEASE=1)
endif()
if(WIN32)
    add_compile_definitions(CG_PLATFORM_WINDOWS=1)
elseif(APPLE)
    add_compile_definitions(CG_PLATFORM_MACOS=1)
elseif(UNIX)
    add_compile_definitions(CG_PLATFORM_LINUX=1)
endif()
if(CYBER_ENABLE_ASAN)
    add_compile_definitions(CG_ASAN=1)
endif()
if(CYBER_ENABLE_UBSAN)
    add_compile_definitions(CG_UBSAN=1)
endif()
if(CYBER_ENABLE_TSAN)
    add_compile_definitions(CG_TSAN=1)
endif()

# This file is included after Photon is added, so the directory-wide
# definitions above apply to engine code only and never leak into the
# renderer's build. The MSVC runtime, which must be shared, is pinned earlier
# in CyberEngineOptions.cmake.

# CMake injects /EHsc into the default MSVC flags. Remove it so each target
# chooses its exception model explicitly without an override warning.
if(MSVC)
    string(REGEX REPLACE "(^| )/EHsc( |$)" "\\1" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    string(STRIP "${CMAKE_CXX_FLAGS}" CMAKE_CXX_FLAGS)
endif()

# ---------------------------------------------------------------------------
# Exception and RTTI model for runtime code
#
# Matches Photon exactly. _HAS_EXCEPTIONS must be uniform across every target
# in the process; mixing values changes standard-library vtable layouts and
# LTO rejects the link (C4743).
# ---------------------------------------------------------------------------
set(CYBER_ENGINE_RUNTIME_OPTIONS "")
if(MSVC)
    if(CYBER_NO_EXCEPTIONS)
        list(APPEND CYBER_ENGINE_RUNTIME_OPTIONS /EHs-c-)
        add_compile_definitions(_HAS_EXCEPTIONS=0)
    else()
        list(APPEND CYBER_ENGINE_RUNTIME_OPTIONS /EHsc)
    endif()
    if(CYBER_NO_RTTI)
        list(APPEND CYBER_ENGINE_RUNTIME_OPTIONS /GR-)
    else()
        list(APPEND CYBER_ENGINE_RUNTIME_OPTIONS /GR)
    endif()
else()
    if(CYBER_NO_EXCEPTIONS)
        list(APPEND CYBER_ENGINE_RUNTIME_OPTIONS -fno-exceptions)
    else()
        list(APPEND CYBER_ENGINE_RUNTIME_OPTIONS -fexceptions)
    endif()
    if(CYBER_NO_RTTI)
        list(APPEND CYBER_ENGINE_RUNTIME_OPTIONS -fno-rtti)
    else()
        list(APPEND CYBER_ENGINE_RUNTIME_OPTIONS -frtti)
    endif()
endif()

# ---------------------------------------------------------------------------
# Warning policy
#
# Applied per target as PRIVATE options. Warnings are build policy, not a link
# dependency, so they never propagate to consumers. Kept identical to Photon so
# code moves between the repositories without new warnings.
# ---------------------------------------------------------------------------
function(cyber_engine_apply_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4
            /permissive-
            /Zc:__cplusplus
            /utf-8
        )
        if(CYBER_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wshadow
        )
        if(CYBER_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
