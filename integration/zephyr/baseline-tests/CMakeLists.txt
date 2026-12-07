# SPDX-License-Identifier: MIT
# Included only by the tests project in an isolated archive of the ZInkCore pin.
set(zp_repo "${CMAKE_CURRENT_LIST_DIR}/../../..")
target_include_directories(zephcore_unit PRIVATE "${zp_repo}/include" "${CMAKE_CURRENT_LIST_DIR}/..")
target_sources(zephcore_unit PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/rx_replay.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../rx_dispatch.c"
    "${zp_repo}/src/rx/classify.c"
    "${zp_repo}/src/ax25/ax25.c")
