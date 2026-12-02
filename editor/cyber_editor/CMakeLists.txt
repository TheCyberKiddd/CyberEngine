cyber_engine_add_module(
    NAME editor
    LAYER 13
    DOMAIN editor
    SOURCES
        src/boot_screen.cpp
        src/boot_screen.h
        src/editor_shell.cpp
        src/editor_shell_project.cpp
        src/editors.cpp
        src/editors.h
        src/log.cpp
        src/log_editor.cpp
        src/log_editor.h
        src/logo_model.cpp
        src/logo_model.h
        src/preferences.cpp
        src/preferences_window.cpp
        src/preferences_window.h
        src/project.cpp
        src/project_dialogs.cpp
        src/project_dialogs.h
        src/render_benchmark.cpp
        src/render_service.cpp
        src/render_service.h
        src/scene.cpp
    PUBLIC_HEADERS
        include/cyber/editor/editor_shell.h
        include/cyber/editor/log.h
        include/cyber/editor/logo_export.h
        include/cyber/editor/preferences.h
        include/cyber/editor/project.h
        include/cyber/editor/render_scene.h
        include/cyber/editor/scene.h
    DEPENDS
        cyber_core
        cyber_math
        cyber_memory
        cyber_platform
        cyber_application
        cyber_serialization
        cyber_widgets
        cyber_render_bridge
)

# The editor loads the renderer plugin from its own directory; programs that
# host the editor copy it there (see cyber_engine_deploy_renderer_plugin).
if(TARGET cyber_editor AND CYBER_ENGINE_RENDERER_PLUGIN)
    target_compile_definitions(cyber_editor PRIVATE
        CYBER_EDITOR_RENDERER_PLUGIN="$<TARGET_FILE_NAME:${CYBER_ENGINE_RENDERER_PLUGIN}>"
    )
endif()

cyber_engine_add_test(
    NAME editor_shell
    SOURCES tests/editor_shell_test.cpp
    DEPENDS cyber_editor cyber_application cyber_platform
)

# The shell test boots the real renderer when the plugin is built, to check
# that workspaces share one device (ADR 0012).
if(TARGET cyber_engine_test_editor_shell)
    cyber_engine_deploy_renderer_plugin(cyber_engine_test_editor_shell)
endif()

cyber_engine_add_test(
    NAME editor_project
    SOURCES tests/project_test.cpp
    DEPENDS cyber_editor cyber_application cyber_platform
)
