set(KEEL_CORTEX_M_COMMON_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Attach shared Cortex-M port, fault blackbox, jump primitive and (baremetal only) SysTick
# timebase to the MCU OBJECT library. FreeRTOS owns SysTick_Handler in RTOS builds.
function(keel_mcu_add_cortex_m)
    cmake_parse_arguments(ARG "" "TARGET;CMSIS_HEADER" "" ${ARGN})
    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "keel_mcu_add_cortex_m() unknown arguments: ${ARG_UNPARSED_ARGUMENTS}")
    endif()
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
        "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_systick.c"
    )
    if(NOT "${KEEL_TARGET_RUNTIME}" STREQUAL "baremetal")
        set_source_files_properties("${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_systick.c" PROPERTIES
            COMPILE_DEFINITIONS "KEEL_CORTEX_M_SYSTICK_NOOP=1"
        )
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

    # Pair with cortex_m_sections.ld.inc + --fatal-warnings so unmapped vendor sections fail
    # at link time instead of silently inheriting .data Flash LMA.
    target_link_options(${ARG_TARGET}
        INTERFACE
            -Wl,--orphan-handling=warn
    )
endfunction()
