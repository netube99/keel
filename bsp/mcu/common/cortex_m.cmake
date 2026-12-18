set(KEEL_CORTEX_M_COMMON_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Attach shared Cortex-M port, fault blackbox, jump primitive and (baremetal only) SysTick
# timebase to the MCU OBJECT library. FreeRTOS owns SysTick_Handler in RTOS builds.
function(keel_mcu_add_cortex_m)
    cmake_parse_arguments(ARG "NO_SYSTICK" "TARGET;CMSIS_HEADER" "" ${ARGN})
    if(NOT ARG_TARGET)
        set(ARG_TARGET "keel_mcu")
    endif()
    if(NOT ARG_CMSIS_HEADER)
        message(FATAL_ERROR "keel_mcu_add_cortex_m() requires CMSIS_HEADER")
    endif()

    set(_cm_srcs
        "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_port.c"
        "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_fault.c"
        "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_jump.c"
    )
    if(NOT ARG_NO_SYSTICK AND NOT "${KEEL_TARGET_RUNTIME}" STREQUAL "freertos")
        list(APPEND _cm_srcs "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_systick.c")
    endif()

    target_sources(${ARG_TARGET}
        PRIVATE
            ${_cm_srcs}
    )

    target_include_directories(${ARG_TARGET}
        PUBLIC
            "${KEEL_CORTEX_M_COMMON_DIR}"
    )

    target_compile_definitions(${ARG_TARGET}
        PRIVATE
            "KEEL_CMSIS_HEADER=\"${ARG_CMSIS_HEADER}\""
    )
endfunction()
