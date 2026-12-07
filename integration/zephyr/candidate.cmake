# SPDX-License-Identifier: MIT
if(NOT DEFINED ZP_PROFILE OR NOT ZP_PROFILE MATCHES "^(meshcore|dual)$")
    message(FATAL_ERROR "Set ZP_PROFILE to meshcore or dual for the offline candidate")
endif()
if(NOT CONFIG_ZEPHCORE_ROLE_COMPANION OR CONFIG_LORA_SHELL OR
   (NOT CONFIG_LORA_SX126X_NATIVE AND NOT CONFIG_LORA_LR11XX))
    message(FATAL_ERROR "Offline candidate requires the pinned SX126x/LR11xx companion setup")
endif()

target_include_directories(app PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../include"
                                       "${CMAKE_CURRENT_LIST_DIR}")
target_sources(app PRIVATE "${CMAKE_CURRENT_LIST_DIR}/tx_events.c"
                           "${CMAKE_CURRENT_LIST_DIR}/offline_radio.c"
                           "${CMAKE_CURRENT_LIST_DIR}/rx_dispatch.c"
                           "${CMAKE_CURRENT_LIST_DIR}/../../src/radio/radio.c"
                           "${CMAKE_CURRENT_LIST_DIR}/../../src/rx/classify.c"
                           "${CMAKE_CURRENT_LIST_DIR}/../../src/ax25/ax25.c")
target_compile_definitions(app PRIVATE ZP_DUAL_PASSIVE=$<STREQUAL:${ZP_PROFILE},dual>)

target_sources(app PRIVATE "${CMAKE_CURRENT_LIST_DIR}/hardware/cad.c"
                           "${CMAKE_CURRENT_LIST_DIR}/hardware/diagnostic.c")
target_compile_definitions(app PRIVATE ZP_DIAG_RING=$<STREQUAL:$ENV{ZP_DIAG_RING},1>)
