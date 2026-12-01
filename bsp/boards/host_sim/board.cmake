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

include("${CMAKE_SOURCE_DIR}/bsp/mcu/host/mcu.cmake")

set(BOARD_RTOS_LIBS "")
if(KEEL_OSAL_BACKEND STREQUAL "freertos")
    set(KEEL_FREERTOS_PORT "POSIX")
    include("${CMAKE_SOURCE_DIR}/bsp/rtos/freertos/freertos.cmake")
    set(BOARD_RTOS_LIBS keel_rtos)
endif()

add_executable(firmware
    ${BOARD_DIR}/board_init.c
    ${BOARD_DIR}/main.c
)

set_target_properties(firmware PROPERTIES
    OUTPUT_NAME "host_sim_rev${BOARD_REV}"
)

target_include_directories(firmware
    PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_link_libraries(firmware
    PRIVATE
        project_warnings
        keel_mcu
        ${BOARD_RTOS_LIBS}
        keel_app
        keel_middleware
        keel_drivers
        keel_hal
        keel_core
)
