# The engine test runner. A developer tool: never installed, never linked into
# a shipping module, and allowed to use exceptions so CE_REQUIRE can end a test.
add_library(cyber_engine_test STATIC
    src/test.cpp
    include/cyber/engine_test/test.h
)
target_include_directories(cyber_engine_test PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(cyber_engine_test PUBLIC cxx_std_20)
cyber_engine_apply_warnings(cyber_engine_test)

if(MSVC)
    target_compile_options(cyber_engine_test PRIVATE /EHsc)
else()
    target_compile_options(cyber_engine_test PRIVATE -fexceptions)
endif()

set_target_properties(cyber_engine_test PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
    FOLDER "Engine/Tests"
)
