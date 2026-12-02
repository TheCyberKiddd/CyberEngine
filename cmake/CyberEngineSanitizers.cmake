include_guard(GLOBAL)

# Driven by the shared CYBER_ENABLE_* options, so the engine and Photon are
# always instrumented together. Mixing instrumented and uninstrumented code in
# one process produces false positives and missed reports.

if(CYBER_ENABLE_TSAN AND (CYBER_ENABLE_ASAN OR CYBER_ENABLE_UBSAN))
    message(FATAL_ERROR "ThreadSanitizer cannot be combined with ASan or UBSan.")
endif()

if(CYBER_ENABLE_ASAN)
    add_compile_definitions(CE_ASAN=1)
    if(MSVC)
        add_compile_options(/fsanitize=address)
        add_link_options(/fsanitize=address)
    else()
        add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address)
    endif()
else()
    add_compile_definitions(CE_ASAN=0)
endif()

if(CYBER_ENABLE_UBSAN)
    if(MSVC)
        message(FATAL_ERROR "MSVC does not support UndefinedBehaviorSanitizer; use clang on Linux.")
    endif()
    add_compile_definitions(CE_UBSAN=1)
    # The vptr check needs RTTI, which runtime code disables.
    add_compile_options(-fsanitize=undefined -fno-sanitize=vptr -fno-omit-frame-pointer)
    add_link_options(-fsanitize=undefined)
else()
    add_compile_definitions(CE_UBSAN=0)
endif()

if(CYBER_ENABLE_TSAN)
    if(MSVC)
        message(FATAL_ERROR "MSVC does not support ThreadSanitizer; use clang on Linux.")
    endif()
    add_compile_definitions(CE_TSAN=1)
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
else()
    add_compile_definitions(CE_TSAN=0)
endif()
