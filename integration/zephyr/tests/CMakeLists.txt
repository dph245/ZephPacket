# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(zephpacket_adapter_tests)

set(repo "${CMAKE_CURRENT_LIST_DIR}/../../..")
target_include_directories(app PRIVATE "${repo}/include" ..)
target_sources(app PRIVATE test_adapter.c test_chip_adapter.c test_hardware_cad.c
    ../active/adapter.c ../active/chip_spi.c ../active/irq_snapshot.c
    ../hardware/cad.c ../hardware/diagnostic.c
    ../tx_events.c ../offline_radio.c ../rx_dispatch.c
    "${repo}/src/radio/radio.c" "${repo}/src/rx/classify.c" "${repo}/src/ax25/ax25.c")
target_compile_definitions(app PRIVATE ZP_DUAL_PASSIVE=$<BOOL:${ZP_DUAL_PASSIVE}>)
target_compile_definitions(app PRIVATE ZP_DIAG_RING=$<BOOL:${ZP_DIAG_RING}>)
