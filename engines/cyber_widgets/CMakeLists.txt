cyber_engine_add_module(
    NAME widgets
    LAYER 8
    DOMAIN runtime
    SOURCES
        src/area.cpp
        src/containers.cpp
        src/context.cpp
        src/controls.cpp
        src/draw_list.cpp
        src/fields.cpp
        src/font.cpp
        src/icons.cpp
        src/menu.cpp
        src/rasterizer.cpp
        src/surface.cpp
        src/text_edit.cpp
        src/theme.cpp
        src/widget.cpp
        src/window_host.cpp
    PUBLIC_HEADERS
        include/cyber/widgets/animation.h
        include/cyber/widgets/area.h
        include/cyber/widgets/callback.h
        include/cyber/widgets/containers.h
        include/cyber/widgets/context.h
        include/cyber/widgets/controls.h
        include/cyber/widgets/draw_list.h
        include/cyber/widgets/event.h
        include/cyber/widgets/fields.h
        include/cyber/widgets/font.h
        include/cyber/widgets/host.h
        include/cyber/widgets/icons.h
        include/cyber/widgets/image.h
        include/cyber/widgets/menu.h
        include/cyber/widgets/rasterizer.h
        include/cyber/widgets/surface.h
        include/cyber/widgets/text_edit.h
        include/cyber/widgets/theme.h
        include/cyber/widgets/types.h
        include/cyber/widgets/widget.h
        include/cyber/widgets/widgets.h
        include/cyber/widgets/window_host.h
    DEPENDS
        cyber_core
        cyber_math
        cyber_memory
        cyber_platform
        cyber_application
)

cyber_engine_add_test(
    NAME widgets_rendering
    SOURCES tests/rendering_test.cpp
    DEPENDS cyber_widgets
)

cyber_engine_add_test(
    NAME widgets_interaction
    SOURCES tests/interaction_test.cpp
    DEPENDS cyber_widgets
)
