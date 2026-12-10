keel_board_setup_rev("1_0")
keel_memory_map_resolve()

include("${CMAKE_SOURCE_DIR}/bsp/mcu/host/mcu.cmake")
keel_board_setup_rtos("POSIX")

set(BOARD_MAIN_SRC "${BOARD_DIR}/main.c")

keel_board_compose_sources(BOARD_SRCS
    CORE "${BOARD_DIR}/board_core.c"
    MODULES diag demo_led
)
if(NOT KEEL_ACTIVE_SLOT STREQUAL "standalone")
    list(APPEND BOARD_SRCS "${BOARD_DIR}/bsp_boot.c")
endif()

add_library(keel_board OBJECT
    ${BOARD_SRCS}
)

target_include_directories(keel_board
    PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}/generated
        ${BOARD_DIR}
)

target_link_libraries(keel_board
    PUBLIC
        keel_mcu
        keel_core
    PRIVATE
        keel_arch_flags
        project_warnings
        ${BOARD_RTOS_LIBS}
)
if(KEEL_TARGET_USE_DRIVERS AND TARGET keel_drivers)
    target_link_libraries(keel_board PUBLIC keel_drivers)
endif()

function(keel_board_configure_executable TARGET_NAME)
    set_target_properties(${TARGET_NAME} PROPERTIES
        OUTPUT_NAME "host_sim_rev${BOARD_REV}_${KEEL_TARGET}"
    )

    target_include_directories(${TARGET_NAME}
        PRIVATE
            ${CMAKE_CURRENT_BINARY_DIR}/generated
    )

    target_link_libraries(${TARGET_NAME}
        PRIVATE
            project_warnings
            keel_arch_flags
            keel_board
            keel_mcu
            ${BOARD_RTOS_LIBS}
    )
endfunction()
