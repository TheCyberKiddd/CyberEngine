cyber_engine_add_module(
    NAME serialization
    LAYER 5
    DOMAIN runtime
    SOURCES
        src/cyber_text.cpp
    PUBLIC_HEADERS
        include/cyber/serialization/cyber_text.h
    DEPENDS
        cyber_core
        cyber_memory
)

cyber_engine_add_test(
    NAME serialization_cyber_text
    SOURCES tests/cyber_text_test.cpp
    DEPENDS cyber_serialization
)
