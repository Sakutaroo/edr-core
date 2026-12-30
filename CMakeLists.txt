cmake_minimum_required(VERSION 3.21)

project(edr-core
    VERSION 0.1.0
    DESCRIPTION "Deterministic static-memory embedded event data recorder in C11"
    LANGUAGES C
)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(EDR_BUILD_TESTS "Build edr-core unit tests" ${PROJECT_IS_TOP_LEVEL})
option(EDR_ENABLE_WERROR "Treat compiler warnings as errors" OFF)
option(EDR_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

add_library(edr_warnings INTERFACE)
target_compile_options(edr_warnings INTERFACE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall>
    $<$<C_COMPILER_ID:GNU,Clang>:-Wextra>
    $<$<C_COMPILER_ID:GNU,Clang>:-Wpedantic>
    $<$<C_COMPILER_ID:GNU,Clang>:-Wconversion>
    $<$<C_COMPILER_ID:GNU,Clang>:-Wshadow>
    $<$<C_COMPILER_ID:GNU,Clang>:-Wstrict-prototypes>
    $<$<C_COMPILER_ID:GNU,Clang>:-Wundef>
)

if(EDR_ENABLE_WERROR)
    target_compile_options(edr_warnings INTERFACE
        $<$<C_COMPILER_ID:GNU,Clang>:-Werror>
    )
endif()

add_library(edr_sanitizers INTERFACE)
if(EDR_ENABLE_SANITIZERS)
    target_compile_options(edr_sanitizers INTERFACE
        $<$<C_COMPILER_ID:GNU,Clang>:-fsanitize=address,undefined>
        $<$<C_COMPILER_ID:GNU,Clang>:-fno-omit-frame-pointer>
    )
    target_link_options(edr_sanitizers INTERFACE
        $<$<C_COMPILER_ID:GNU,Clang>:-fsanitize=address,undefined>
    )
endif()

add_library(edr_core STATIC
    src/edr_crc.c
    src/edr_codec.c
    include/edr/edr_types.h
    include/edr/edr_hal.h
    include/edr/edr_core.h
)
add_library(edr::core ALIAS edr_core)

set_target_properties(edr_core PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)

target_compile_features(edr_core PUBLIC c_std_11)

target_include_directories(edr_core
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(edr_core
    PRIVATE
    edr_warnings
    edr_sanitizers
)

if(EDR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
