# Scoped compiler warning & reproducibility targets for project-owned code (BARR-C:2018 alignment).
# Never apply globally; link explicitly to self-written targets only.
option(ENABLE_WERROR "Treat compiler warnings as errors on project targets" OFF)
set(KEEL_STACK_USAGE_LIMIT "" CACHE STRING "Optional per-function stack usage limit override (bytes)")
# Reproducible build path mapping (strips host absolute paths from __FILE__ & debug info).
add_library(keel_repro_flags INTERFACE)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(keel_repro_flags INTERFACE
        "-fmacro-prefix-map=${CMAKE_SOURCE_DIR}=."
        "-fdebug-prefix-map=${CMAKE_SOURCE_DIR}=."
        "-fmacro-prefix-map=${CMAKE_BINARY_DIR}=."
        "-fdebug-prefix-map=${CMAKE_BINARY_DIR}=."
        $<$<AND:$<C_COMPILER_ID:GNU>,$<COMPILE_LANGUAGE:C,CXX>>:-fstack-usage>
    )
endif()
add_library(project_warnings INTERFACE)
add_library(project_base_stack_limit INTERFACE)
add_library(project_task_stack_limit INTERFACE)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(project_warnings INTERFACE
        -Wall
        -Wextra
        -Wshadow
        -Wundef
        -Wdouble-promotion
        -Wformat=2
        -Wnull-dereference
        -Wswitch-default
        -Wsign-compare
        -Wcast-qual
        -Wwrite-strings
        -Wredundant-decls
        -Wpointer-arith
        -Wfloat-equal
        -Wvla
        -Werror=return-type
        # C-only flags isolated so C++ upper-layer targets can safely link project_warnings
        $<$<COMPILE_LANGUAGE:C>:-Wstrict-prototypes>
        $<$<COMPILE_LANGUAGE:C>:-Wmissing-prototypes>
        $<$<COMPILE_LANGUAGE:C>:-Wnested-externs>
        $<$<COMPILE_LANGUAGE:C>:-Werror=implicit-function-declaration>
    )
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(project_warnings INTERFACE
            -Wcast-align=strict
            -Wlogical-op
            -Wduplicated-cond
        )
        if(NOT DEFINED KEEL_SANITIZER OR KEEL_SANITIZER STREQUAL "none")
            if(NOT "${KEEL_STACK_USAGE_LIMIT}" STREQUAL "")
                target_compile_options(project_base_stack_limit INTERFACE
                    "-Werror=stack-usage=${KEEL_STACK_USAGE_LIMIT}"
                )
                target_compile_options(project_task_stack_limit INTERFACE
                    "-Werror=stack-usage=${KEEL_STACK_USAGE_LIMIT}"
                )
            elseif(CMAKE_CROSSCOMPILING)
                set(_keel_task_lim "320")
                if(DEFINED KEEL_TARGET_STACK_LIMIT AND NOT "${KEEL_TARGET_STACK_LIMIT}" STREQUAL "")
                    set(_keel_task_lim "${KEEL_TARGET_STACK_LIMIT}")
                endif()
                set(_keel_base_lim "320")
                if(_keel_task_lim LESS 320)
                    set(_keel_base_lim "${_keel_task_lim}")
                endif()
                math(EXPR _keel_task_dbg "${_keel_task_lim} * 2")
                math(EXPR _keel_base_dbg "${_keel_base_lim} * 2")
                target_compile_options(project_base_stack_limit INTERFACE
                    $<$<CONFIG:Debug>:-Werror=stack-usage=${_keel_base_dbg}>
                    $<$<NOT:$<CONFIG:Debug>>:-Werror=stack-usage=${_keel_base_lim}>
                )
                target_compile_options(project_task_stack_limit INTERFACE
                    $<$<CONFIG:Debug>:-Werror=stack-usage=${_keel_task_dbg}>
                    $<$<NOT:$<CONFIG:Debug>>:-Werror=stack-usage=${_keel_task_lim}>
                )
            endif()
        endif()
    elseif(CMAKE_C_COMPILER_ID MATCHES "Clang")
        target_compile_options(project_warnings INTERFACE
            -Wcast-align
        )
    endif()
    if(ENABLE_WERROR)
        target_compile_options(project_warnings INTERFACE -Werror)
    endif()
endif()
