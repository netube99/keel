# AT-START-F437 V1.0 board: memory-map SSOT, AT32F437 MCU port, optional diagnosis and RTOS.

set(KEEL_BOARD_TAG "at_start_f437")
set(KEEL_BOARD_LD_SRC "${KEEL_BOARD_DIR}/board.ld.S")
# Optional board-module whitelist: top level appends KEEL_TARGET_BOARD_MODULES as bsp_<mod>.c.
set(KEEL_BOARD_MODULE_NAMES "")

# Optional pyOCD flash target parameters (read by keel_firmware_add_flash_target()).
set(PYOCD_PROBE_UID "" CACHE STRING "Optional CMSIS-DAP probe unique ID")
set(PYOCD_FREQ "1000k" CACHE STRING "SWD clock frequency passed to pyOCD (e.g. 250k, 1000k)")
set(PYOCD_EXTRA_ARGS "" CACHE STRING "Optional extra pyOCD flash flags (e.g. -M halt -e sector)")

set(KEEL_MCU_PART "AT32F437ZMT7")
include("${CMAKE_SOURCE_DIR}/bsp/mcu/demo_at32f437/mcu.cmake")
include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/newlib_noheap.cmake")

set(KEEL_BOARD_LD_INCLUDES
    "${KEEL_BOARD_DIR}"
    "${KEEL_CORTEX_M_COMMON_DIR}"
)
set(KEEL_BOARD_LD_DEPS
    "${KEEL_BOARD_DIR}/board_memmap.h"
    "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_sections.ld.inc"
)

set(BOARD_DIAG_USE_UART 0)
set(BOARD_DIAG_USE_RTT 0)
set(BOARD_DIAG_LIBS "")
if(KEEL_TARGET_DIAG STREQUAL "uart" OR KEEL_TARGET_DIAG STREQUAL "both")
    set(BOARD_DIAG_USE_UART 1)
endif()
if(KEEL_TARGET_DIAG STREQUAL "rtt" OR KEEL_TARGET_DIAG STREQUAL "both")
    set(BOARD_DIAG_USE_RTT 1)
    include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/segger_rtt.cmake")
    list(APPEND BOARD_DIAG_LIBS keel_segger_rtt)
endif()

set(BOARD_RTOS_LIBS "")
if(KEEL_TARGET_RUNTIME STREQUAL "freertos")
    # KEEL_FREERTOS_PORT_SRCS/INC are supplied by bsp/mcu/demo_at32f437/mcu.cmake.
    include("${CMAKE_SOURCE_DIR}/bsp/rtos/freertos/freertos.cmake")
    list(APPEND BOARD_RTOS_LIBS keel_rtos)
endif()

set(KEEL_BOARD_LINK_LIBS
    keel_newlib_noheap
    ${BOARD_DIAG_LIBS}
    ${BOARD_RTOS_LIBS}
)

add_library(keel_board OBJECT
    ${KEEL_BOARD_DIR}/board.c
)

target_compile_definitions(keel_board
    PRIVATE
        BOARD_DIAG_USE_UART=${BOARD_DIAG_USE_UART}
        BOARD_DIAG_USE_RTT=${BOARD_DIAG_USE_RTT}
)

target_include_directories(keel_board
    PUBLIC
        ${KEEL_BOARD_DIR}
    PRIVATE
        ${KEEL_BOARD_DIR}/cfg
)

target_link_libraries(keel_board
    PUBLIC
        keel_mcu
        keel_core
    PRIVATE
        keel_arch_flags
        project_warnings
        ${BOARD_DIAG_LIBS}
        ${BOARD_RTOS_LIBS}
)

# Board-owned flash target (device + CMSIS pack); top level wires firmware artifacts/flash.
function(keel_board_add_flash_target TARGET_NAME)
    keel_firmware_add_flash_target(
        "${TARGET_NAME}"
        "_at32f437zmt7"
        "${CMAKE_SOURCE_DIR}/third_party/packs/ArteryTek.AT32F435_437_DFP.2.2.9.pack"
    )
endfunction()
