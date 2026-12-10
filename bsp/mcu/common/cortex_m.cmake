set(KEEL_CORTEX_M_COMMON_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Attach shared Cortex-M OSAL, 1 ms SysTick, fixed-RAM fault persistence,
# and (in multi-firmware slot builds) Boot -> App jump trampoline to keel_mcu.
function(keel_mcu_add_cortex_m)
    cmake_parse_arguments(ARG "" "TARGET;CMSIS_HEADER" "" ${ARGN})
    if(NOT ARG_TARGET)
        set(ARG_TARGET "keel_mcu")
    endif()
    if(NOT ARG_CMSIS_HEADER)
        message(FATAL_ERROR "keel_mcu_add_cortex_m() requires CMSIS_HEADER")
    endif()

    set(KEEL_CORTEX_M_CMSIS_HEADER "${ARG_CMSIS_HEADER}" CACHE INTERNAL "Active Cortex-M CMSIS header")

    set(_cm_srcs
        "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_osal.c"
        "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_systick.c"
        "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_fault.c"
    )
    if(NOT KEEL_ACTIVE_SLOT STREQUAL "standalone")
        list(APPEND _cm_srcs "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_jump.c")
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

# Attach shared Cortex-M multi-firmware BSP glue (RAM_HANDOFF, slot inspect, confirm, jump, reboot)
# to keel_board ONLY in non-standalone builds so standalone firmware stays zero-overhead and links
# weak keel_boot_* stubs cleanly.
function(keel_board_add_cortex_m_boot)
    cmake_parse_arguments(ARG "" "TARGET;CMSIS_HEADER" "" ${ARGN})
    if(NOT ARG_TARGET)
        set(ARG_TARGET "keel_board")
    endif()
    if(NOT ARG_CMSIS_HEADER)
        set(ARG_CMSIS_HEADER "${KEEL_CORTEX_M_CMSIS_HEADER}")
    endif()
    if(NOT ARG_CMSIS_HEADER)
        message(FATAL_ERROR "keel_board_add_cortex_m_boot() requires CMSIS_HEADER (call keel_mcu_add_cortex_m first)")
    endif()

    if(NOT KEEL_ACTIVE_SLOT STREQUAL "standalone")
        target_sources(${ARG_TARGET}
            PRIVATE
                "${KEEL_CORTEX_M_COMMON_DIR}/cortex_m_boot.c"
        )
        target_compile_definitions(${ARG_TARGET}
            PRIVATE
                "KEEL_CMSIS_HEADER=\"${ARG_CMSIS_HEADER}\""
        )
    endif()
endfunction()
