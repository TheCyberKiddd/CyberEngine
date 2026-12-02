include_guard(GLOBAL)

# Platform macros are always defined as 0 or 1 (see CyberEngineCompiler.cmake).
set(CYBER_ENGINE_PLATFORM_WINDOWS OFF)
set(CYBER_ENGINE_PLATFORM_LINUX OFF)
set(CYBER_ENGINE_PLATFORM_MACOS OFF)

if(WIN32)
    set(CYBER_ENGINE_PLATFORM_WINDOWS ON)
    set(CYBER_ENGINE_PLATFORM_NAME "Windows")
elseif(APPLE)
    set(CYBER_ENGINE_PLATFORM_MACOS ON)
    set(CYBER_ENGINE_PLATFORM_NAME "macOS")
elseif(UNIX)
    set(CYBER_ENGINE_PLATFORM_LINUX ON)
    set(CYBER_ENGINE_PLATFORM_NAME "Linux")
else()
    message(FATAL_ERROR "Cyber Engine: unsupported platform ${CMAKE_SYSTEM_NAME}")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Cyber Engine supports 64-bit targets only.")
endif()

add_compile_definitions(
    CE_PLATFORM_WINDOWS=$<BOOL:${CYBER_ENGINE_PLATFORM_WINDOWS}>
    CE_PLATFORM_LINUX=$<BOOL:${CYBER_ENGINE_PLATFORM_LINUX}>
    CE_PLATFORM_MACOS=$<BOOL:${CYBER_ENGINE_PLATFORM_MACOS}>
)

if(CYBER_ENGINE_PLATFORM_WINDOWS)
    # Keep <windows.h> lean and free of min/max macros wherever it is included.
    add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
