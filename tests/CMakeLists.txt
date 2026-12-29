add_library(unity STATIC
    third_party/unity/unity.c
)

target_include_directories(unity SYSTEM PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/unity
)

add_executable(test_placeholder
    test_placeholder.c
)

set_target_properties(test_placeholder PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)

target_link_libraries(test_placeholder
    PRIVATE
    edr::core
    unity
    edr_warnings
    edr_sanitizers
)

add_test(NAME placeholder_test COMMAND test_placeholder)
