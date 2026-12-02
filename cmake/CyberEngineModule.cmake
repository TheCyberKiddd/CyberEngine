include_guard(GLOBAL)

# Every helper here uses the cyber_engine_ prefix. CMake functions are global,
# and Photon defines cyber_add_module / cyber_add_test when built from source;
# reusing those names would silently redefine Photon's build logic.

set(CYBER_ENGINE_MANIFEST "${PROJECT_SOURCE_DIR}/engines/modules.json")
set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CYBER_ENGINE_MANIFEST}")

# Returns TRUE in `out` when code of `domain` is part of this build.
function(cyber_engine_domain_enabled domain out)
    if(domain STREQUAL "runtime")
        set(${out} TRUE PARENT_SCOPE)
    elseif(domain STREQUAL "developer")
        set(${out} ${CYBER_ENGINE_BUILD_DEVELOPER} PARENT_SCOPE)
    elseif(domain STREQUAL "editor")
        set(${out} ${CYBER_ENGINE_BUILD_EDITOR} PARENT_SCOPE)
    else()
        message(FATAL_ERROR "Cyber Engine: unknown domain '${domain}'")
    endif()
endfunction()

function(_cyber_engine_folder_for_domain domain out)
    if(domain STREQUAL "runtime")
        set(${out} "Engine/Runtime" PARENT_SCOPE)
    elseif(domain STREQUAL "developer")
        set(${out} "Engine/Developer" PARENT_SCOPE)
    else()
        set(${out} "Engine/Editor" PARENT_SCOPE)
    endif()
endfunction()

# Maps a manifest dependency (cyber_x, x, or cybergraphics_api) to a target.
function(_cyber_engine_resolve_dependency dep out)
    if(dep STREQUAL "cybergraphics_api" OR dep STREQUAL "graphics_api")
        set(target cyber::graphics_api)
    elseif(dep MATCHES "^cyber_(.+)$")
        set(target cyber::${CMAKE_MATCH_1})
    else()
        set(target cyber::${dep})
    endif()
    if(NOT TARGET ${target})
        message(FATAL_ERROR
            "Cyber Engine: dependency '${dep}' resolves to ${target}, which does not exist. "
            "Engine modules are added in manifest order; Photon targets come from "
            "cmake/CyberEnginePhoton.cmake.")
    endif()
    set(${out} ${target} PARENT_SCOPE)
endfunction()

function(_cyber_engine_apply_common target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    cyber_engine_apply_warnings(${target})
    if(CYBER_ENGINE_RUNTIME_OPTIONS)
        target_compile_options(${target} PRIVATE ${CYBER_ENGINE_RUNTIME_OPTIONS})
    endif()
    set_target_properties(${target} PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
    )
endfunction()

# cyber_engine_add_module(
#   NAME <short-name>
#   LAYER <layer>
#   DOMAIN <runtime|developer|editor>
#   SOURCES <files...>
#   [PUBLIC_HEADERS <files...>]
#   [DEPENDS <module-or-contract...>]        public dependencies
#   [PRIVATE_DEPS <module-or-contract...>]   implementation-only dependencies
# )
#
# Creates the static library cyber_<name> with the alias cyber::<name>.
# scripts/layer_check.py verifies that NAME, LAYER, DOMAIN, and every
# dependency agree with engines/modules.json.
function(cyber_engine_add_module)
    cmake_parse_arguments(ARG "" "NAME;LAYER;DOMAIN" "SOURCES;PUBLIC_HEADERS;DEPENDS;PRIVATE_DEPS" ${ARGN})

    foreach(required NAME LAYER DOMAIN SOURCES)
        if(NOT ARG_${required})
            message(FATAL_ERROR "cyber_engine_add_module(${ARG_NAME}): ${required} is required")
        endif()
    endforeach()

    cyber_engine_domain_enabled(${ARG_DOMAIN} enabled)
    if(NOT enabled)
        message(FATAL_ERROR
            "cyber_engine_add_module(${ARG_NAME}): the ${ARG_DOMAIN} domain is disabled in this build")
    endif()

    set(target cyber_${ARG_NAME})
    if(TARGET ${target} OR TARGET cyber::${ARG_NAME})
        message(FATAL_ERROR "cyber_engine_add_module: ${target} already exists (name reserved by Photon?)")
    endif()

    add_library(${target} STATIC ${ARG_SOURCES} ${ARG_PUBLIC_HEADERS})
    add_library(cyber::${ARG_NAME} ALIAS ${target})
    _cyber_engine_apply_common(${target})

    target_include_directories(${target}
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_link_libraries(${target} PUBLIC cyber::engine_build)

    foreach(dep IN LISTS ARG_DEPENDS)
        _cyber_engine_resolve_dependency(${dep} resolved)
        target_link_libraries(${target} PUBLIC ${resolved})
    endforeach()
    foreach(dep IN LISTS ARG_PRIVATE_DEPS)
        _cyber_engine_resolve_dependency(${dep} resolved)
        target_link_libraries(${target} PRIVATE ${resolved})
    endforeach()

    _cyber_engine_folder_for_domain(${ARG_DOMAIN} folder)
    set_target_properties(${target} PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        FOLDER "${folder}"
        CYBER_ENGINE_DOMAIN ${ARG_DOMAIN}
        CYBER_ENGINE_LAYER ${ARG_LAYER}
    )
endfunction()

# cyber_engine_add_test(
#   NAME <test-name>
#   SOURCES <files...>
#   [DEPENDS <module-or-contract...>]
# )
#
# The executable is cyber_engine_test_<name>; the CTest name is <name>.
# Tests link the engine test runner (tools/test, target cyber_engine_test).
function(cyber_engine_add_test)
    if(NOT CYBER_ENGINE_BUILD_TESTS)
        return()
    endif()

    cmake_parse_arguments(ARG "" "NAME" "SOURCES;DEPENDS" ${ARGN})
    if(NOT ARG_NAME OR NOT ARG_SOURCES)
        message(FATAL_ERROR "cyber_engine_add_test: NAME and SOURCES are required")
    endif()
    if(NOT TARGET cyber_engine_test)
        message(FATAL_ERROR
            "cyber_engine_add_test(${ARG_NAME}): the engine test runner (tools/test) is not built yet")
    endif()

    get_property(known GLOBAL PROPERTY CYBER_ENGINE_TEST_NAMES)
    if(ARG_NAME IN_LIST known)
        message(FATAL_ERROR "cyber_engine_add_test: duplicate test name ${ARG_NAME}")
    endif()
    set_property(GLOBAL APPEND PROPERTY CYBER_ENGINE_TEST_NAMES ${ARG_NAME})

    set(target cyber_engine_test_${ARG_NAME})
    add_executable(${target} ${ARG_SOURCES})
    cyber_engine_apply_warnings(${target})

    # Tests keep exceptions for standard-library test helpers but match the
    # runtime RTTI setting so polymorphic engine types share one ABI.
    if(MSVC)
        target_compile_options(${target} PRIVATE /EHsc $<$<BOOL:${CYBER_NO_RTTI}>:/GR->)
    else()
        target_compile_options(${target} PRIVATE -fexceptions $<$<BOOL:${CYBER_NO_RTTI}>:-fno-rtti>)
    endif()

    foreach(dep IN LISTS ARG_DEPENDS)
        _cyber_engine_resolve_dependency(${dep} resolved)
        target_link_libraries(${target} PRIVATE ${resolved})
    endforeach()
    target_link_libraries(${target} PRIVATE cyber_engine_test)

    set_target_properties(${target} PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO
        OUTPUT_NAME ${ARG_NAME}
        FOLDER "Engine/Tests"
    )
    add_test(NAME ${ARG_NAME} COMMAND ${target})
endfunction()

# cyber_engine_add_program(
#   NAME <program-name>            matches programs/<name> and the manifest
#   DOMAIN <runtime|developer|editor>
#   SOURCES <files...>
#   [DEPENDS <module-or-contract...>]
#   [GUI]                          WIN32 subsystem on Windows
# )
function(cyber_engine_add_program)
    cmake_parse_arguments(ARG "GUI" "NAME;DOMAIN" "SOURCES;DEPENDS" ${ARGN})
    foreach(required NAME DOMAIN SOURCES)
        if(NOT ARG_${required})
            message(FATAL_ERROR "cyber_engine_add_program(${ARG_NAME}): ${required} is required")
        endif()
    endforeach()

    if(ARG_GUI)
        add_executable(${ARG_NAME} WIN32 ${ARG_SOURCES})
        # GUI programs keep the standard main(argc, argv) entry point.
        if(MSVC)
            target_link_options(${ARG_NAME} PRIVATE /ENTRY:mainCRTStartup)
        endif()
    else()
        add_executable(${ARG_NAME} ${ARG_SOURCES})
    endif()
    _cyber_engine_apply_common(${ARG_NAME})
    target_link_libraries(${ARG_NAME} PRIVATE cyber::engine_build)

    foreach(dep IN LISTS ARG_DEPENDS)
        _cyber_engine_resolve_dependency(${dep} resolved)
        target_link_libraries(${ARG_NAME} PRIVATE ${resolved})
    endforeach()

    set_target_properties(${ARG_NAME} PROPERTIES
        FOLDER "Programs"
        CYBER_ENGINE_DOMAIN ${ARG_DOMAIN}
    )
endfunction()

# Adds every module and program whose manifest status is not "planned", in
# manifest order, honouring the domain switches. The manifest is the only
# list of modules; there is no second list in CMake to keep in sync.
function(cyber_engine_add_registered_modules)
    file(READ "${CYBER_ENGINE_MANIFEST}" manifest)

    string(JSON domain_count LENGTH "${manifest}" domains)
    math(EXPR domain_last "${domain_count} - 1")
    foreach(i RANGE ${domain_last})
        string(JSON domain_name GET "${manifest}" domains ${i} name)
        string(JSON domain_path GET "${manifest}" domains ${i} path)
        set(path_${domain_name} "${domain_path}")
    endforeach()

    set(active_modules "")
    string(JSON module_count LENGTH "${manifest}" modules)
    math(EXPR module_last "${module_count} - 1")
    foreach(i RANGE ${module_last})
        string(JSON name GET "${manifest}" modules ${i} name)
        string(JSON domain GET "${manifest}" modules ${i} domain)
        string(JSON status GET "${manifest}" modules ${i} status)
        if(status STREQUAL "planned")
            continue()
        endif()
        cyber_engine_domain_enabled(${domain} enabled)
        if(enabled)
            add_subdirectory("${PROJECT_SOURCE_DIR}/${path_${domain}}/${name}")
            list(APPEND active_modules ${name})
        endif()
    endforeach()

    set(active_programs "")
    if(CYBER_ENGINE_BUILD_PROGRAMS)
        string(JSON program_count LENGTH "${manifest}" programs)
        math(EXPR program_last "${program_count} - 1")
        foreach(i RANGE ${program_last})
            string(JSON name GET "${manifest}" programs ${i} name)
            string(JSON domain GET "${manifest}" programs ${i} domain)
            string(JSON status GET "${manifest}" programs ${i} status)
            if(status STREQUAL "planned")
                continue()
            endif()
            cyber_engine_domain_enabled(${domain} enabled)
            if(enabled)
                add_subdirectory("${PROJECT_SOURCE_DIR}/programs/${name}")
                list(APPEND active_programs ${name})
            endif()
        endforeach()
    endif()

    list(LENGTH active_modules active_module_count)
    list(LENGTH active_programs active_program_count)
    message(STATUS
        "Cyber Engine: ${active_module_count} of ${module_count} sub-engines active, "
        "${active_program_count} programs active")
endfunction()

# cyber_engine_deploy_renderer_plugin(<target>)
#
# Builds the renderer plugin with <target> and copies it next to the target's
# executable, where the editor and runtime look for it. Does nothing when the
# build has no renderer plugin (viewports then show a placeholder).
function(cyber_engine_deploy_renderer_plugin target)
    if(NOT CYBER_ENGINE_RENDERER_PLUGIN OR NOT TARGET ${CYBER_ENGINE_RENDERER_PLUGIN})
        return()
    endif()
    # A custom target, not a post-build step: a post-build step runs only when
    # <target> relinks, so a rebuilt plugin was left stale next to an unchanged
    # executable. copy_if_different keeps the always-run step cheap.
    set(deploy ${target}_deploy_renderer_plugin)
    add_custom_target(${deploy}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:${CYBER_ENGINE_RENDERER_PLUGIN}>"
            "$<TARGET_FILE_DIR:${target}>"
        COMMENT "Deploying the renderer plugin next to ${target}"
        VERBATIM
    )
    add_dependencies(${deploy} ${CYBER_ENGINE_RENDERER_PLUGIN})
    add_dependencies(${target} ${deploy})
endfunction()
