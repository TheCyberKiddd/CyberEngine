cyber_engine_add_module(
    NAME scripting
    LAYER 8
    DOMAIN runtime
    SOURCES
        src/cyber_module.cpp
        src/cyber_module.h
        src/flow_graph.cpp
        src/python_include.h
        src/python_runtime.cpp
    PUBLIC_HEADERS
        include/cyber/scripting/flow_graph.h
        include/cyber/scripting/flow_host.h
        include/cyber/scripting/python_runtime.h
    DEPENDS
        cyber_core
        cyber_memory
        cyber_platform
        cyber_serialization
)

# --- CPython, the one exception to ADR 0004 (ADR 0022) ---------------------
#
# Found on the build machine, never stored in the repository. Set
# CYBER_ENGINE_PYTHON_ROOT to use an install other than the registered one.
set(CYBER_ENGINE_PYTHON_ROOT "" CACHE PATH "CPython 3.14 install to embed (empty: find it)")
if(CYBER_ENGINE_PYTHON_ROOT)
    set(Python3_ROOT_DIR "${CYBER_ENGINE_PYTHON_ROOT}")
endif()
find_package(Python3 3.14 EXACT QUIET COMPONENTS Interpreter Development.Embed)

if(Python3_FOUND AND Python3_STDLIB)
    set(_python_version "${Python3_VERSION_MAJOR}${Python3_VERSION_MINOR}")
    get_filename_component(_python_home "${Python3_EXECUTABLE}" DIRECTORY)
    set(_python_dll "${_python_home}/python${_python_version}.dll")
    if(NOT EXISTS "${_python_dll}" AND Python3_RUNTIME_LIBRARY_DIRS)
        list(GET Python3_RUNTIME_LIBRARY_DIRS 0 _python_runtime_dir)
        set(_python_dll "${_python_runtime_dir}/python${_python_version}.dll")
    endif()
endif()

if(Python3_FOUND AND Python3_STDLIB AND EXISTS "${_python_dll}")
    target_link_libraries(cyber_scripting PRIVATE Python3::Python)
    target_compile_definitions(cyber_scripting PRIVATE CYBER_SCRIPTING_HAS_PYTHON=1)

    # The standard library, compiled and zipped by the same CPython.
    set(_python_zip "${CMAKE_BINARY_DIR}/python-runtime/python${_python_version}.zip")
    add_custom_command(
        OUTPUT "${_python_zip}"
        COMMAND "${Python3_EXECUTABLE}" -I -B "${PROJECT_SOURCE_DIR}/tools/python/make_stdlib_zip.py"
                "${Python3_STDLIB}" "${_python_zip}"
        DEPENDS "${PROJECT_SOURCE_DIR}/tools/python/make_stdlib_zip.py"
        COMMENT "Packing the Python ${Python3_VERSION} standard library"
        VERBATIM)
    add_custom_target(cyber_python_runtime DEPENDS "${_python_zip}")
    set_target_properties(cyber_python_runtime PROPERTIES FOLDER "Engine/Runtime")

    set(CYBER_ENGINE_PYTHON_FOUND TRUE CACHE INTERNAL "CPython is embedded")
    set(CYBER_ENGINE_PYTHON_DLL "${_python_dll}" CACHE INTERNAL "python3XX.dll to deploy")
    set(CYBER_ENGINE_PYTHON_ZIP "${_python_zip}" CACHE INTERNAL "Standard library zip to deploy")
    set(CYBER_ENGINE_PYTHON_LICENSE "${_python_home}/LICENSE.txt" CACHE INTERNAL "CPython license")
    message(STATUS "Cyber Engine: embedding Python ${Python3_VERSION} from ${_python_home}")
else()
    target_compile_definitions(cyber_scripting PRIVATE CYBER_SCRIPTING_HAS_PYTHON=0)
    set(CYBER_ENGINE_PYTHON_FOUND FALSE CACHE INTERNAL "CPython is embedded")
    message(STATUS "Cyber Engine: Python 3.14 not found; Flow scripting is unavailable in this build "
                   "(install CPython 3.14 or set CYBER_ENGINE_PYTHON_ROOT)")
endif()
set(CYBER_ENGINE_PYTHON_PACKAGE "${CMAKE_CURRENT_SOURCE_DIR}/python" CACHE INTERNAL "The cyber package")

# cyber_engine_deploy_python(<target>)
#
# Places what the embedded interpreter needs next to <target>: python3XX.dll,
# python3XX.zip (the standard library), python/cyber (the engine's package)
# and python/PYTHON_LICENSE.txt.
#
# The files are copied on every build (a separate target the program depends
# on), so editing a .py file never leaves a stale copy behind even though the
# program itself does not relink.
function(cyber_engine_deploy_python target)
    if(NOT CYBER_ENGINE_PYTHON_FOUND)
        return()
    endif()
    set(copy_target "${target}_python_files")
    add_custom_target(${copy_target}
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${target}>/python"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CYBER_ENGINE_PYTHON_DLL}" "$<TARGET_FILE_DIR:${target}>"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CYBER_ENGINE_PYTHON_ZIP}" "$<TARGET_FILE_DIR:${target}>"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "$<TARGET_FILE_DIR:${target}>/python/cyber"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CYBER_ENGINE_PYTHON_PACKAGE}/cyber"
                "$<TARGET_FILE_DIR:${target}>/python/cyber"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CYBER_ENGINE_PYTHON_LICENSE}"
                "$<TARGET_FILE_DIR:${target}>/python/PYTHON_LICENSE.txt"
        COMMENT "Deploying Python for ${target}"
        VERBATIM)
    set_target_properties(${copy_target} PROPERTIES FOLDER "Engine/Runtime")
    add_dependencies(${copy_target} cyber_python_runtime)
    add_dependencies(${target} ${copy_target})
endfunction()

cyber_engine_add_test(
    NAME scripting_flow_graph
    SOURCES tests/flow_graph_test.cpp
    DEPENDS cyber_scripting
)

cyber_engine_add_test(
    NAME scripting_python
    SOURCES tests/python_test.cpp
    DEPENDS cyber_scripting
)
if(TARGET cyber_engine_test_scripting_python)
    cyber_engine_deploy_python(cyber_engine_test_scripting_python)
endif()
