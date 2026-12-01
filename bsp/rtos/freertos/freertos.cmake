set(FREERTOS_SRC_DIR "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel")

if(NOT EXISTS "${FREERTOS_SRC_DIR}/tasks.c")
    message(FATAL_ERROR "FreeRTOS-Kernel LTS not found at ${FREERTOS_SRC_DIR}")
endif()

if(KEEL_FREERTOS_PORT STREQUAL "ARM_CM0")
    set(FREERTOS_PORT_SRCS
        ${FREERTOS_SRC_DIR}/portable/GCC/ARM_CM0/port.c
        ${FREERTOS_SRC_DIR}/portable/GCC/ARM_CM0/portasm.c
    )
    set(FREERTOS_PORT_INC
        ${FREERTOS_SRC_DIR}/portable/GCC/ARM_CM0
    )
    set(FREERTOS_PORT_LIBS at32l021_sdk)
    set(FREERTOS_PORT_DEF KEEL_FREERTOS_PORT_ARM_CM0=1)
elseif(KEEL_FREERTOS_PORT STREQUAL "POSIX")
    set(FREERTOS_PORT_SRCS
        ${FREERTOS_SRC_DIR}/portable/ThirdParty/GCC/Posix/port.c
        ${FREERTOS_SRC_DIR}/portable/ThirdParty/GCC/Posix/utils/wait_for_event.c
    )
    set(FREERTOS_PORT_INC
        ${FREERTOS_SRC_DIR}/portable/ThirdParty/GCC/Posix
        ${FREERTOS_SRC_DIR}/portable/ThirdParty/GCC/Posix/utils
    )
    set(FREERTOS_PORT_LIBS pthread)
    set(FREERTOS_PORT_DEF KEEL_FREERTOS_PORT_POSIX=1)
else()
    message(FATAL_ERROR "Unsupported KEEL_FREERTOS_PORT='${KEEL_FREERTOS_PORT}'")
endif()

add_library(freertos_kernel STATIC
    ${FREERTOS_SRC_DIR}/list.c
    ${FREERTOS_SRC_DIR}/queue.c
    ${FREERTOS_SRC_DIR}/tasks.c
    ${FREERTOS_PORT_SRCS}
)

target_include_directories(freertos_kernel
    SYSTEM PUBLIC
        ${FREERTOS_SRC_DIR}/include
        ${FREERTOS_PORT_INC}
    PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}
)

target_link_libraries(freertos_kernel
    PUBLIC
        ${FREERTOS_PORT_LIBS}
        keel_core
)

target_compile_options(freertos_kernel PRIVATE -w)
if(KEEL_FREERTOS_PORT STREQUAL "POSIX")
    target_compile_definitions(freertos_kernel PRIVATE _GNU_SOURCE)
endif()

add_library(keel_rtos OBJECT
    ${CMAKE_CURRENT_LIST_DIR}/osal_freertos.c
)

target_link_libraries(keel_rtos
    PUBLIC
        freertos_kernel
        keel_hal
        keel_core
    PRIVATE
        project_warnings
)

add_compile_definitions(
    KEEL_USE_FREERTOS=1
    ${FREERTOS_PORT_DEF}
)
