cyber_engine_add_module(
    NAME application
    LAYER 5
    DOMAIN runtime
    SOURCES
        src/application_win32.cpp
        src/child_window_win32.cpp
        src/clipboard_win32.cpp
        src/file_system_win32.cpp
        src/icon_win32.cpp
        src/input.cpp
        src/paths_win32.cpp
        src/system_font_win32.cpp
        src/utf8.cpp
        src/window_win32.cpp
        src/win32_internal.h
    PUBLIC_HEADERS
        include/cyber/application/application.h
        include/cyber/application/child_window.h
        include/cyber/application/clipboard.h
        include/cyber/application/events.h
        include/cyber/application/file_system.h
        include/cyber/application/icon.h
        include/cyber/application/input.h
        include/cyber/application/paths.h
        include/cyber/application/system_font.h
        include/cyber/application/types.h
        include/cyber/application/utf8.h
        include/cyber/application/window.h
    DEPENDS
        cyber_core
        cyber_memory
)

if(WIN32)
    target_link_libraries(cyber_application PRIVATE user32 gdi32 dwmapi shell32 ole32 comdlg32)
endif()

cyber_engine_add_test(
    NAME application_utf8
    SOURCES tests/utf8_test.cpp
    DEPENDS cyber_application
)

cyber_engine_add_test(
    NAME application_platform
    SOURCES tests/platform_test.cpp
    DEPENDS cyber_application cyber_memory
)

cyber_engine_add_test(
    NAME application_file_system
    SOURCES tests/file_system_test.cpp
    DEPENDS cyber_application cyber_memory cyber_platform
)
