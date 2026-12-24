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
