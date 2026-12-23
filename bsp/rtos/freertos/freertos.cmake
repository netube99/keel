set(FREERTOS_SRC_DIR "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel")

if(NOT EXISTS "${FREERTOS_SRC_DIR}/tasks.c")
    message(FATAL_ERROR "FreeRTOS-Kernel not found at ${FREERTOS_SRC_DIR}")
endif()

# Caller (bsp/mcu/<chip>/mcu.cmake or host test) delegates portable sources & include paths.
if(NOT DEFINED KEEL_FREERTOS_PORT_SRCS OR "${KEEL_FREERTOS_PORT_SRCS}" STREQUAL "")
    message(FATAL_ERROR "KEEL_FREERTOS_PORT_SRCS must be set before including freertos.cmake.")
endif()
if(NOT DEFINED KEEL_FREERTOS_PORT_INC OR "${KEEL_FREERTOS_PORT_INC}" STREQUAL "")
    message(FATAL_ERROR "KEEL_FREERTOS_PORT_INC must be set before including freertos.cmake.")
endif()

add_library(freertos_kernel STATIC
    ${FREERTOS_SRC_DIR}/event_groups.c
    ${FREERTOS_SRC_DIR}/list.c
    ${FREERTOS_SRC_DIR}/queue.c
    ${FREERTOS_SRC_DIR}/stream_buffer.c
    ${FREERTOS_SRC_DIR}/tasks.c
    ${FREERTOS_SRC_DIR}/timers.c
    ${KEEL_FREERTOS_PORT_SRCS}
)

# Target-scoped RTOS macros (never global add_compile_definitions: Zone A stays isolated)
target_compile_definitions(freertos_kernel PUBLIC KEEL_USE_FREERTOS=1)
if(KEEL_FREERTOS_PORT_POSIX)
    target_compile_definitions(freertos_kernel PUBLIC KEEL_FREERTOS_PORT_POSIX=1)
    target_compile_definitions(freertos_kernel PRIVATE _GNU_SOURCE)
endif()

target_include_directories(freertos_kernel
    SYSTEM PUBLIC ${FREERTOS_SRC_DIR}/include ${KEEL_FREERTOS_PORT_INC}
    PUBLIC ${CMAKE_CURRENT_LIST_DIR}
)
# Expose ONLY cfg/freertos/ so callers see freertos_port_cfg.h without leaking the board root.
if(DEFINED KEEL_BOARD_DIR AND EXISTS "${KEEL_BOARD_DIR}/cfg/freertos")
    target_include_directories(freertos_kernel PUBLIC ${KEEL_BOARD_DIR}/cfg/freertos)
endif()
target_link_libraries(freertos_kernel PUBLIC ${KEEL_FREERTOS_PORT_LIBS} keel_core)
if(TARGET keel_arch_flags)
    target_link_libraries(freertos_kernel PRIVATE keel_arch_flags)
endif()
target_compile_options(freertos_kernel PRIVATE -w)

add_library(keel_rtos OBJECT ${CMAKE_CURRENT_LIST_DIR}/freertos_port.c)
target_link_libraries(keel_rtos PUBLIC freertos_kernel keel_core)
if(TARGET keel_arch_flags)
    target_link_libraries(keel_rtos PRIVATE keel_arch_flags)
endif()
if(TARGET project_warnings)
    target_link_libraries(keel_rtos PRIVATE project_warnings)
endif()
