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
    )
endif()
add_library(project_warnings INTERFACE)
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
            -fstack-usage
        )
        if(NOT DEFINED KEEL_SANITIZER OR KEEL_SANITIZER STREQUAL "none")
            if(NOT "${KEEL_STACK_USAGE_LIMIT}" STREQUAL "")
                target_compile_options(project_warnings INTERFACE
                    "-Werror=stack-usage=${KEEL_STACK_USAGE_LIMIT}"
                )
            elseif(CMAKE_CROSSCOMPILING)
                set(_keel_non_debug_stack_limit "320")
                if(DEFINED KEEL_TARGET_STACK_LIMIT AND NOT "${KEEL_TARGET_STACK_LIMIT}" STREQUAL "")
                    set(_keel_non_debug_stack_limit "${KEEL_TARGET_STACK_LIMIT}")
                endif()
                math(EXPR _keel_debug_stack_limit "${_keel_non_debug_stack_limit} * 2")
                target_compile_options(project_warnings INTERFACE
                    $<$<CONFIG:Debug>:-Werror=stack-usage=${_keel_debug_stack_limit}>
                    $<$<NOT:$<CONFIG:Debug>>:-Werror=stack-usage=${_keel_non_debug_stack_limit}>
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
