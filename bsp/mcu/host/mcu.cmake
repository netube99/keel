add_library(keel_mcu OBJECT
    ${CMAKE_CURRENT_LIST_DIR}/gpio.c
    ${CMAKE_CURRENT_LIST_DIR}/time.c
    ${CMAKE_CURRENT_LIST_DIR}/uart.c
    ${CMAKE_CURRENT_LIST_DIR}/osal_port.c
)

target_include_directories(keel_mcu
    PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}
)

target_compile_definitions(keel_mcu
    PRIVATE
        _POSIX_C_SOURCE=200809L
)

target_link_libraries(keel_mcu
    PUBLIC
        keel_hal
        keel_core
    PRIVATE
        project_warnings
)
