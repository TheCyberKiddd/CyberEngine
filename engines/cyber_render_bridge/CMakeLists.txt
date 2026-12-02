cyber_engine_add_module(
    NAME render_bridge
    LAYER 9
    DOMAIN runtime
    SOURCES
        src/async_viewport.cpp
        src/conversion.cpp
        src/renderer.cpp
    PUBLIC_HEADERS
        include/cyber/render_bridge/async_viewport.h
        include/cyber/render_bridge/conversion.h
        include/cyber/render_bridge/renderer.h
        include/cyber/render_bridge/types.h
    DEPENDS
        cyber_core
        cyber_memory
        cyber_platform
    PRIVATE_DEPS
        cyber_plugin_host
        cybergraphics_api
)

# The renderer plugin this bridge drives. Built on demand (Photon is added with
# EXCLUDE_FROM_ALL) and placed next to every program that links the bridge.
if(TARGET cyber_photon_renderer_plugin)
    set(CYBER_ENGINE_RENDERER_PLUGIN cyber_photon_renderer_plugin CACHE INTERNAL "Renderer plugin target")
else()
    set(CYBER_ENGINE_RENDERER_PLUGIN "" CACHE INTERNAL "Renderer plugin target")
    message(STATUS "Cyber Engine: Photon renderer plugin unavailable (needs Direct3D 12 and fxc); viewports show a placeholder")
endif()

cyber_engine_add_test(
    NAME render_bridge_conversion
    SOURCES tests/conversion_test.cpp
    DEPENDS cyber_render_bridge
)

cyber_engine_add_test(
    NAME render_bridge_viewport
    SOURCES tests/viewport_test.cpp
    DEPENDS cyber_render_bridge cyber_memory cyber_platform
)
if(TARGET cyber_engine_test_render_bridge_viewport AND CYBER_ENGINE_RENDERER_PLUGIN)
    target_compile_definitions(cyber_engine_test_render_bridge_viewport PRIVATE
        CYBER_TEST_RENDERER_PLUGIN="$<TARGET_FILE:${CYBER_ENGINE_RENDERER_PLUGIN}>"
    )
    add_dependencies(cyber_engine_test_render_bridge_viewport ${CYBER_ENGINE_RENDERER_PLUGIN})
endif()
