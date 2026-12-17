# Scoped compiler warning & reproducibility targets for project-owned code (BARR-C:2018 alignment).
# Never apply globally; link explicitly to self-written targets only.
include(CheckCCompilerFlag)
option(ENABLE_WERROR "Treat compiler warnings as errors on project targets" OFF)
option(ENABLE_ANALYZER "Enable GCC -fanalyzer static analysis on project targets" OFF)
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
        if(ENABLE_ANALYZER AND (NOT DEFINED KEEL_SANITIZER OR KEEL_SANITIZER STREQUAL "none"))
            target_compile_options(project_warnings INTERFACE
                $<$<COMPILE_LANGUAGE:C>:-fanalyzer>
            )
            check_c_compiler_flag("-Wno-analyzer-infinite-loop" KEEL_HAS_NO_ANALYZER_INFINITE_LOOP)
            if(KEEL_HAS_NO_ANALYZER_INFINITE_LOOP)
                target_compile_options(project_warnings INTERFACE
                    $<$<COMPILE_LANGUAGE:C>:-Wno-analyzer-infinite-loop>
                )
            endif()
        endif()
        if(NOT DEFINED KEEL_SANITIZER OR KEEL_SANITIZER STREQUAL "none")
            if(NOT "${KEEL_STACK_USAGE_LIMIT}" STREQUAL "")
                target_compile_options(project_warnings INTERFACE
                    "-Werror=stack-usage=${KEEL_STACK_USAGE_LIMIT}"
                )
            elseif(NOT CMAKE_CROSSCOMPILING)
                # Host x86_64 SysV ABI varargs save area (176 B) exceeds embedded 320 B/256 B limits.
                target_compile_options(project_warnings INTERFACE
                    -Werror=stack-usage=640
                )
            else()
                set(_keel_non_debug_stack_limit "320")
                if(DEFINED KEEL_TARGET_STACK_LIMIT AND NOT "${KEEL_TARGET_STACK_LIMIT}" STREQUAL "")
                    set(_keel_non_debug_stack_limit "${KEEL_TARGET_STACK_LIMIT}")
                endif()
                target_compile_options(project_warnings INTERFACE
                    $<$<CONFIG:Debug>:-Werror=stack-usage=640>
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
elseif(MSVC)
    target_compile_options(project_warnings INTERFACE /W4)
    if(ENABLE_WERROR)
        target_compile_options(project_warnings INTERFACE /WX)
    endif()
endif()
