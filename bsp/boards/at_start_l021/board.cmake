if(NOT DEFINED BOARD_REV OR "${BOARD_REV}" STREQUAL "")
    set(BOARD_REV "1_0")
endif()

set(BOARD_DIR "${CMAKE_CURRENT_LIST_DIR}")
set(BOARD_REV_HEADER "${BOARD_DIR}/revs/rev_${BOARD_REV}.h")
if(NOT EXISTS "${BOARD_REV_HEADER}")
    message(FATAL_ERROR "Board revision header not found: ${BOARD_REV_HEADER}")
endif()

configure_file(
    "${BOARD_REV_HEADER}"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/board_rev_cfg.h"
    COPYONLY
)

include("${CMAKE_SOURCE_DIR}/bsp/mcu/at32l021/mcu.cmake")

set(BOARD_RTOS_LIBS "")
if(KEEL_OSAL_BACKEND STREQUAL "freertos")
    set(KEEL_FREERTOS_PORT "ARM_CM0")
    include("${CMAKE_SOURCE_DIR}/bsp/rtos/freertos/freertos.cmake")
    set(BOARD_RTOS_LIBS keel_rtos)
endif()

set(BOARD_DIAG_LIBS "")
set(BOARD_DIAG_USE_UART 0)
set(BOARD_DIAG_USE_RTT 0)
if(KEEL_DIAG_BACKEND STREQUAL "uart" OR KEEL_DIAG_BACKEND STREQUAL "both")
    set(BOARD_DIAG_USE_UART 1)
endif()
if(KEEL_DIAG_BACKEND STREQUAL "rtt" OR KEEL_DIAG_BACKEND STREQUAL "both")
    include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/segger_rtt.cmake")
    set(BOARD_DIAG_LIBS keel_segger_rtt)
    set(BOARD_DIAG_USE_RTT 1)
endif()

add_executable(firmware
    ${BOARD_DIR}/board_init.c
    ${BOARD_DIR}/main.c
    ${BOARD_DIR}/irq.c
)

target_compile_definitions(firmware
    PRIVATE
        BOARD_DIAG_USE_UART=${BOARD_DIAG_USE_UART}
        BOARD_DIAG_USE_RTT=${BOARD_DIAG_USE_RTT}
)

target_include_directories(firmware
    PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}/generated
        ${BOARD_DIR}
)

target_link_options(firmware
    PRIVATE
        -mcpu=cortex-m0plus
        -mthumb
        --specs=nano.specs
        -Wl,--gc-sections
        -Wl,--fatal-warnings
        -Wl,--print-memory-usage
        "-T${BOARD_DIR}/at32l021c8t7.ld"
)

target_link_libraries(firmware
    PRIVATE
        project_warnings
        keel_mcu
        ${BOARD_DIAG_LIBS}
        ${BOARD_RTOS_LIBS}
        keel_app
        keel_middleware
        keel_drivers
        keel_core
)

keel_configure_firmware_artifacts(firmware)

find_program(PYOCD_EXECUTABLE pyocd)
set(AT32L021_PACK "${CMAKE_SOURCE_DIR}/third_party/packs/ArteryTek.AT32L021_DFP.2.0.9.pack")
set(PYOCD_PROBE_UID "" CACHE STRING "Optional CMSIS-DAP probe unique ID")
if(PYOCD_EXECUTABLE AND EXISTS "${AT32L021_PACK}")
    set(PYOCD_UID_ARG "")
    if(NOT "${PYOCD_PROBE_UID}" STREQUAL "")
        set(PYOCD_UID_ARG -u "${PYOCD_PROBE_UID}")
    endif()
    add_custom_target(flash
        COMMAND "${PYOCD_EXECUTABLE}" flash
                --pack "${AT32L021_PACK}"
                -t at32l021c8t7
                ${PYOCD_UID_ARG}
                "$<TARGET_FILE:firmware>"
        DEPENDS firmware
        USES_TERMINAL
        COMMENT "Flashing firmware to AT32L021C8T7 via pyOCD CMSIS-DAP"
    )
endif()
