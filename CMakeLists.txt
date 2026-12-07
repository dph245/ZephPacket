# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.16)
project(ZephPacket LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(ZEPHPACKET_SANITIZERS "Enable address and undefined-behavior sanitizers" OFF)

add_library(zephpacket_ax25 STATIC src/ax25/ax25.c)
target_include_directories(zephpacket_ax25 PUBLIC include)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(zephpacket_ax25 PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

if(ZEPHPACKET_SANITIZERS)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "ZEPHPACKET_SANITIZERS requires a GCC or Clang toolchain")
    endif()
    target_compile_options(zephpacket_ax25 PUBLIC -fsanitize=address,undefined
                           -fno-omit-frame-pointer -fno-sanitize-recover=all)
    target_link_options(zephpacket_ax25 PUBLIC -fsanitize=address,undefined)
endif()

add_library(zephpacket_rx STATIC src/rx/classify.c)
target_link_libraries(zephpacket_rx PUBLIC zephpacket_ax25)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(zephpacket_rx PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

add_library(zephpacket_radio STATIC src/radio/radio.c)
target_include_directories(zephpacket_radio PUBLIC include)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(zephpacket_radio PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()
if(ZEPHPACKET_SANITIZERS)
    target_compile_options(zephpacket_radio PUBLIC -fsanitize=address,undefined
                           -fno-omit-frame-pointer -fno-sanitize-recover=all)
    target_link_options(zephpacket_radio PUBLIC -fsanitize=address,undefined)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(ax25_host_tests tests/ax25/test_ax25.c)
    target_link_libraries(ax25_host_tests PRIVATE zephpacket_ax25)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(ax25_host_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
    endif()
    add_test(NAME ax25_host_tests COMMAND ax25_host_tests)
    add_test(NAME ax25_golden_vectors
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/ax25/golden_vectors.py"
                --check)

    foreach(target IN ITEMS test_classify fuzz_rx)
        add_executable(${target} tests/rx/${target}.c)
        target_link_libraries(${target} PRIVATE zephpacket_rx)
        if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
        endif()
        add_test(NAME ${target} COMMAND ${target})
    endforeach()
    add_test(NAME mesh_vectors
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/rx/mesh_vectors.py"
                --check)

    add_executable(test_irq_snapshot
        integration/zephyr/active/irq_snapshot.c integration/zephyr/active/test_irq_snapshot.c)
    target_link_libraries(test_irq_snapshot PRIVATE zephpacket_radio)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(test_irq_snapshot PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
    endif()
    add_test(NAME test_irq_snapshot COMMAND test_irq_snapshot)

    add_executable(test_radio tests/radio/test_radio.c)
    target_link_libraries(test_radio PRIVATE zephpacket_radio)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(test_radio PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
    endif()
    add_test(NAME test_radio COMMAND test_radio)
endif()
