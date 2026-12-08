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

if("$ENV{ZP_RX_ACCEPTANCE}" STREQUAL "1")
    if(NOT ZP_PROFILE STREQUAL "dual" OR NOT CONFIG_LORA_SX126X_NATIVE OR
       NOT CONFIG_BT OR CONFIG_WIFI OR NOT CONFIG_UART_CONSOLE OR
       CONFIG_ZEPHCORE_LORA_RX_DUTY_CYCLE OR NOT CONFIG_LOG_MODE_DEFERRED OR
       NOT CONFIG_LOG_BACKEND_UART OR NOT CONFIG_ZEPHCORE_MAX_CONTACTS EQUAL 120 OR
       NOT "$ENV{ZP_DIAG_RING}" STREQUAL "1")
        message(FATAL_ERROR "Heltec acceptance requires dual continuous RX, deferred UART logging and 120 contacts")
    endif()
    target_sources(app PRIVATE "${CMAKE_CURRENT_LIST_DIR}/hardware/acceptance.c")
    target_compile_definitions(app PRIVATE ZP_RX_ACCEPTANCE=1)
else()
    target_compile_definitions(app PRIVATE ZP_RX_ACCEPTANCE=0)
endif()

if("$ENV{ZP_SX1262_P1}" STREQUAL "1")
    if(NOT "$ENV{ZP_RX_ACCEPTANCE}" STREQUAL "1")
        message(FATAL_ERROR "SX1262 P1 diagnostics require the Heltec acceptance profile")
    endif()
    zephyr_compile_definitions(ZP_SX1262_P1=1)
    target_sources(app PRIVATE "${CMAKE_CURRENT_LIST_DIR}/hardware/sx1262_p1.c")
endif()

if("$ENV{ZP_SX1262_TX_LAB}" STREQUAL "1")
    if(NOT CONFIG_BOARD_HELTEC_WIFI_LORA32_V3 OR NOT CONFIG_HWINFO OR NOT CONFIG_PRINTK OR
       NOT "$ENV{ZP_RX_ACCEPTANCE}" STREQUAL "1" OR "$ENV{ZP_SX1262_P1}" STREQUAL "1")
        message(FATAL_ERROR "The one-shot SX1262 TX lab requires Heltec V3 and the BLE acceptance profile")
    endif()
    zephyr_compile_definitions(ZP_SX1262_TX_LAB=1)
    target_sources(app PRIVATE "${CMAKE_CURRENT_LIST_DIR}/hardware/sx1262_tx_lab.c")
endif()
