add_library(unity STATIC
    third_party/unity/unity.c
)

target_include_directories(unity SYSTEM PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/unity
)

function(edr_add_test TEST_NAME)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "INTERNAL" "" "SOURCES")

    add_executable(${TEST_NAME}
        ${TEST_NAME}.c
        ${ARG_SOURCES}
    )

    set_target_properties(${TEST_NAME} PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )

    if(ARG_INTERNAL)
        target_include_directories(${TEST_NAME}
            PRIVATE
            ${PROJECT_SOURCE_DIR}/src
        )
    endif()

    target_link_libraries(${TEST_NAME}
        PRIVATE
        edr::core
        unity
        edr_warnings
        edr_sanitizers
    )

    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
endfunction()

edr_add_test(test_crc INTERNAL)
edr_add_test(test_codec INTERNAL)
edr_add_test(test_core SOURCES fake_hal.c)
edr_add_test(test_recovery INTERNAL SOURCES fake_hal.c)
