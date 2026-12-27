include("${CMAKE_SOURCE_DIR}/bsp/mcu/demo_mps2/mcu.cmake")

set(KEEL_BOARD_TAG "mps2_an386")
set(KEEL_BOARD_LD_SRC "${CMAKE_CURRENT_LIST_DIR}/board.ld.S")
set(KEEL_BOARD_LD_INCLUDES "${CMAKE_CURRENT_LIST_DIR}")
set(KEEL_BOARD_MODULE_NAMES "sensor")
set(KEEL_BOARD_LINK_LIBS keel_newlib_noheap)

add_library(keel_board OBJECT "${CMAKE_CURRENT_LIST_DIR}/bsp_board.c")
target_include_directories(keel_board PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(keel_board
    PUBLIC
        keel_mcu
    PRIVATE
        keel_arch_flags
        project_warnings
)
if(KEEL_TARGET_DIAG STREQUAL "rtt")
    include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/segger_rtt.cmake")
    target_compile_definitions(keel_board PRIVATE BOARD_DIAG_RTT=1)
    target_link_libraries(keel_board PRIVATE keel_segger_rtt)
    list(APPEND KEEL_BOARD_LINK_LIBS keel_segger_rtt)
elseif(KEEL_TARGET_DIAG STREQUAL "uart")
    target_compile_definitions(keel_board PRIVATE BOARD_DIAG_UART=1)
endif()
