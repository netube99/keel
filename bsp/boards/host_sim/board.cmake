keel_board_setup_rev("1_0")

include("${CMAKE_SOURCE_DIR}/bsp/mcu/host/mcu.cmake")
keel_board_setup_rtos("POSIX")

set(BOARD_MAIN_SRC "${BOARD_DIR}/main.c")

add_library(keel_board OBJECT
    ${BOARD_DIR}/board_init.c
)

target_include_directories(keel_board
    PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_link_libraries(keel_board
    PUBLIC
        keel_mcu
        keel_core
        keel_drivers
    PRIVATE
        keel_arch_flags
        project_warnings
        ${BOARD_RTOS_LIBS}
)

function(keel_board_configure_executable TARGET_NAME)
    set_target_properties(${TARGET_NAME} PROPERTIES
        OUTPUT_NAME "host_sim_rev${BOARD_REV}"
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
