set(FREERTOS_SRC_DIR "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel")

if(NOT EXISTS "${FREERTOS_SRC_DIR}/tasks.c")
    message(FATAL_ERROR "FreeRTOS-Kernel not found at ${FREERTOS_SRC_DIR}")
endif()

if(NOT DEFINED FREERTOS_PORT_LIBS)
    set(FREERTOS_PORT_LIBS "")
endif()

# Built-in ports compiled by active presets (ARM_CM0 firmware, POSIX host tests).
# A new MCU/RTOS port arrives together with a real board preset (AGENTS §2.6).
if(KEEL_FREERTOS_PORT STREQUAL "ARM_CM0")
    set(FREERTOS_PORT_SRCS
        ${FREERTOS_SRC_DIR}/portable/GCC/ARM_CM0/port.c
        ${FREERTOS_SRC_DIR}/portable/GCC/ARM_CM0/portasm.c
    )
    set(FREERTOS_PORT_INC ${FREERTOS_SRC_DIR}/portable/GCC/ARM_CM0)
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
elseif(DEFINED KEEL_FREERTOS_PORT_SRCS AND DEFINED KEEL_FREERTOS_PORT_INC)
    set(FREERTOS_PORT_SRCS ${KEEL_FREERTOS_PORT_SRCS})
    set(FREERTOS_PORT_INC ${KEEL_FREERTOS_PORT_INC})
    set(FREERTOS_PORT_DEF KEEL_FREERTOS_PORT_CUSTOM=1)
else()
    message(FATAL_ERROR
        "Unsupported KEEL_FREERTOS_PORT='${KEEL_FREERTOS_PORT}'. "
        "Use ARM_CM0, POSIX, or define KEEL_FREERTOS_PORT_SRCS and KEEL_FREERTOS_PORT_INC."
    )
endif()

add_library(freertos_kernel STATIC
    ${FREERTOS_SRC_DIR}/event_groups.c
    ${FREERTOS_SRC_DIR}/list.c
    ${FREERTOS_SRC_DIR}/queue.c
    ${FREERTOS_SRC_DIR}/stream_buffer.c
    ${FREERTOS_SRC_DIR}/tasks.c
    ${FREERTOS_SRC_DIR}/timers.c
    ${FREERTOS_PORT_SRCS}
)

# Target-scoped RTOS macros (never global add_compile_definitions: Zone A stays isolated)
target_compile_definitions(freertos_kernel PUBLIC KEEL_USE_FREERTOS=1 ${FREERTOS_PORT_DEF})
target_include_directories(freertos_kernel
    SYSTEM PUBLIC ${FREERTOS_SRC_DIR}/include ${FREERTOS_PORT_INC}
    PUBLIC ${CMAKE_CURRENT_LIST_DIR}
)
# Expose ONLY cfg/freertos/ so callers see freertos_port_cfg.h without leaking the board root.
if(DEFINED KEEL_FREERTOS_CFG_DIR AND NOT "${KEEL_FREERTOS_CFG_DIR}" STREQUAL ""
   AND EXISTS "${KEEL_FREERTOS_CFG_DIR}")
    target_include_directories(freertos_kernel PUBLIC "${KEEL_FREERTOS_CFG_DIR}")
elseif(DEFINED KEEL_BOARD_DIR AND EXISTS "${KEEL_BOARD_DIR}/cfg/freertos")
    target_include_directories(freertos_kernel PUBLIC ${KEEL_BOARD_DIR}/cfg/freertos)
endif()
target_link_libraries(freertos_kernel PUBLIC ${FREERTOS_PORT_LIBS} keel_core)
if(TARGET keel_arch_flags)
    target_link_libraries(freertos_kernel PRIVATE keel_arch_flags)
endif()
target_compile_options(freertos_kernel PRIVATE -w)
if(KEEL_FREERTOS_PORT STREQUAL "POSIX")
    target_compile_definitions(freertos_kernel PRIVATE _GNU_SOURCE)
endif()

add_library(keel_rtos OBJECT ${CMAKE_CURRENT_LIST_DIR}/freertos_port.c)
target_link_libraries(keel_rtos PUBLIC freertos_kernel keel_core)
if(TARGET keel_arch_flags)
    target_link_libraries(keel_rtos PRIVATE keel_arch_flags)
endif()
if(TARGET project_warnings)
    target_link_libraries(keel_rtos PRIVATE project_warnings)
endif()
