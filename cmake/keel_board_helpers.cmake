# Shared board-level CMake helpers to avoid boilerplate duplication across boards.

macro(keel_board_setup_rev DEFAULT_REV)
    if(NOT DEFINED BOARD_REV OR "${BOARD_REV}" STREQUAL "")
        set(BOARD_REV "${DEFAULT_REV}")
    endif()

    set(BOARD_DIR "${CMAKE_CURRENT_LIST_DIR}")
    set(BOARD_REV_HEADER "${BOARD_DIR}/revs/rev_${BOARD_REV}.h")
    if(NOT EXISTS "${BOARD_REV_HEADER}")
        message(FATAL_ERROR "Board revision header not found: ${BOARD_REV_HEADER}")
    endif()

    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
    file(COPY_FILE
        "${BOARD_REV_HEADER}"
        "${CMAKE_CURRENT_BINARY_DIR}/generated/board_rev_cfg.h"
        ONLY_IF_DIFFERENT
    )
endmacro()

macro(keel_board_setup_rtos PORT_NAME)
    set(BOARD_RTOS_LIBS "")
    if(KEEL_OSAL_BACKEND STREQUAL "freertos")
        set(KEEL_FREERTOS_PORT "${PORT_NAME}")
        include("${CMAKE_SOURCE_DIR}/bsp/rtos/freertos/freertos.cmake")
        set(BOARD_RTOS_LIBS keel_rtos)
        if(TARGET keel_mcu)
            target_compile_definitions(keel_mcu PRIVATE KEEL_USE_FREERTOS=1)
        endif()
    endif()
endmacro()

macro(keel_board_setup_diag)
    set(BOARD_DIAG_LIBS "")
    set(BOARD_DIAG_USE_UART 0)
    set(BOARD_DIAG_USE_RTT 0)
    if(KEEL_DIAG_BACKEND STREQUAL "uart" OR KEEL_DIAG_BACKEND STREQUAL "both")
        set(BOARD_DIAG_USE_UART 1)
    endif()
    if(KEEL_DIAG_BACKEND STREQUAL "rtt" OR KEEL_DIAG_BACKEND STREQUAL "both")
        include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/segger_rtt.cmake")
        set(BOARD_DIAG_LIBS keel_segger_rtt)
        set(BOARD_DIAG_USE_RTT 1)
    endif()
endmacro()

# Compose board sources from always-on CORE files plus ONLY opt-in KEEL_BOARD_MODULES
# whitelisted in MODULES (each '<mod>' resolves to ${BOARD_DIR}/bsp_<mod>.c).
function(keel_board_compose_sources OUT_VAR)
    cmake_parse_arguments(ARG "" "" "CORE;MODULES" ${ARGN})
    set(_srcs ${ARG_CORE})
    if(DEFINED KEEL_BOARD_MODULES)
        foreach(_mod IN LISTS KEEL_BOARD_MODULES)
            list(FIND ARG_MODULES "${_mod}" _mod_idx)
            if(_mod_idx EQUAL -1)
                message(FATAL_ERROR
                    "Unknown KEEL_BOARD_MODULES entry '${_mod}' for board '${BOARD}' "
                    "(supported: ${ARG_MODULES})"
                )
            endif()
            set(_mod_file "${BOARD_DIR}/bsp_${_mod}.c")
            if(NOT EXISTS "${_mod_file}")
                message(FATAL_ERROR "Board module source not found: ${_mod_file}")
            endif()
            list(APPEND _srcs "${_mod_file}")
        endforeach()
    endif()
    set(${OUT_VAR} "${_srcs}" PARENT_SCOPE)
endfunction()
