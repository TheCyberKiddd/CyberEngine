set(cyber_editor_app_sources src/main.cpp)

if(WIN32)
    # Embed the engine icon and version information.
    set(CYBER_EDITOR_ICON "${PROJECT_SOURCE_DIR}/content/engine/branding/cyber_engine.ico")
    file(TO_NATIVE_PATH "${CYBER_EDITOR_ICON}" CYBER_EDITOR_ICON)
    string(REPLACE "\\" "\\\\" CYBER_EDITOR_ICON "${CYBER_EDITOR_ICON}")
    configure_file(resources/cyber_editor_app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/cyber_editor_app.rc" @ONLY)
    list(APPEND cyber_editor_app_sources "${CMAKE_CURRENT_BINARY_DIR}/cyber_editor_app.rc"
        # Merged into the linker's manifest: declares Windows 8+ for layered child windows.
        resources/cyber_editor_app.manifest)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/content/engine/branding/cyber_engine.ico")
endif()

cyber_engine_add_program(
    NAME cyber_editor_app
    DOMAIN editor
    GUI
    SOURCES
        ${cyber_editor_app_sources}
    DEPENDS
        cyber_core
        cyber_memory
        cyber_platform
        cyber_application
        cyber_widgets
        cyber_editor
)

set_target_properties(cyber_editor_app PROPERTIES OUTPUT_NAME CyberEditor)

# The viewports render through the Photon plugin, loaded from beside the exe.
cyber_engine_deploy_renderer_plugin(cyber_editor_app)

# Installed application (scripts/install.ps1): the editor and its renderer
# plugin side by side, as one component so Photon's own SDK install rules stay
# out of it.
install(TARGETS cyber_editor_app RUNTIME DESTINATION . COMPONENT CyberEditor)
if(CYBER_ENGINE_RENDERER_PLUGIN AND TARGET ${CYBER_ENGINE_RENDERER_PLUGIN})
    install(FILES "$<TARGET_FILE:${CYBER_ENGINE_RENDERER_PLUGIN}>" DESTINATION . COMPONENT CyberEditor)
endif()
# The engine icon, which the Start menu shortcut uses.
install(FILES "${PROJECT_SOURCE_DIR}/content/engine/branding/cyber_engine.ico" DESTINATION . COMPONENT CyberEditor)

# The interface font (PT Sans, SIL Open Font License; see
# content/engine/fonts/PTSans-OFL.txt), loaded privately from fonts/ beside the
# executable, in the build tree and once installed.
set(cyber_editor_fonts
    "${PROJECT_SOURCE_DIR}/content/engine/fonts/PTSans-Regular.ttf"
    "${PROJECT_SOURCE_DIR}/content/engine/fonts/PTSans-Bold.ttf"
    "${PROJECT_SOURCE_DIR}/content/engine/fonts/PTSans-OFL.txt"
)
add_custom_target(cyber_editor_app_deploy_fonts
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:cyber_editor_app>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${cyber_editor_fonts} "$<TARGET_FILE_DIR:cyber_editor_app>/fonts"
    COMMENT "Deploying the interface fonts next to cyber_editor_app"
    VERBATIM
)
add_dependencies(cyber_editor_app cyber_editor_app_deploy_fonts)
install(FILES ${cyber_editor_fonts} DESTINATION fonts COMPONENT CyberEditor)
