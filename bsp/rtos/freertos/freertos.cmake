# Build FreeRTOS-Kernel + keel_rtos with caller-delegated portable sources & include paths.
function(keel_freertos_add_port)
    cmake_parse_arguments(ARG "POSIX" "" "SRCS;INC;LIBS" ${ARGN})
    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "keel_freertos_add_port() unknown arguments: ${ARG_UNPARSED_ARGUMENTS}")
    endif()

    set(_freertos_src_dir "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel")
    if(NOT EXISTS "${_freertos_src_dir}/tasks.c")
        message(FATAL_ERROR "FreeRTOS-Kernel not found at ${_freertos_src_dir}")
    endif()
    if(NOT ARG_SRCS)
        message(FATAL_ERROR "keel_freertos_add_port() requires SRCS")
    endif()
    if(NOT ARG_INC)
        message(FATAL_ERROR "keel_freertos_add_port() requires INC")
    endif()
    if(TARGET freertos_kernel)
        message(FATAL_ERROR "keel_freertos_add_port() may only be called once per build")
    endif()

    add_library(freertos_kernel STATIC
        ${_freertos_src_dir}/event_groups.c
        ${_freertos_src_dir}/list.c
        ${_freertos_src_dir}/queue.c
        ${_freertos_src_dir}/stream_buffer.c
        ${_freertos_src_dir}/tasks.c
        ${ARG_SRCS}
    )

    # Target-scoped RTOS macros (never global add_compile_definitions: Zone A stays isolated)
    target_compile_definitions(freertos_kernel PUBLIC KEEL_USE_RTOS=1 KEEL_USE_FREERTOS=1)
    if(ARG_POSIX)
        target_compile_definitions(freertos_kernel PUBLIC KEEL_FREERTOS_PORT_POSIX=1)
        target_compile_definitions(freertos_kernel PRIVATE _GNU_SOURCE)
    endif()

    target_include_directories(freertos_kernel
        SYSTEM PUBLIC ${_freertos_src_dir}/include ${ARG_INC}
    )
    target_include_directories(freertos_kernel
        PUBLIC ${CMAKE_CURRENT_FUNCTION_LIST_DIR}
    )
    # Expose ONLY cfg/freertos/ so callers see freertos_port_cfg.h without leaking the board root.
    if(ARG_POSIX)
        if(KEEL_HOST_FREERTOS_CFG_DIR AND EXISTS "${KEEL_HOST_FREERTOS_CFG_DIR}")
            target_include_directories(freertos_kernel PUBLIC "${KEEL_HOST_FREERTOS_CFG_DIR}")
        endif()
    elseif(DEFINED KEEL_BOARD_DIR AND EXISTS "${KEEL_BOARD_DIR}/cfg/freertos")
        target_include_directories(freertos_kernel PUBLIC "${KEEL_BOARD_DIR}/cfg/freertos")
    endif()
    target_link_libraries(freertos_kernel PUBLIC ${ARG_LIBS} keel_core PRIVATE keel_platform_flags)
    target_compile_options(freertos_kernel PRIVATE -w)

    add_library(keel_rtos OBJECT ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/freertos_port.c)
    target_link_libraries(keel_rtos PUBLIC freertos_kernel keel_core PRIVATE keel_platform_flags)
    if(TARGET project_warnings)
        target_link_libraries(keel_rtos PRIVATE project_warnings)
    endif()
endfunction()
