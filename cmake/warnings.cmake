# Scoped compiler warning & reproducibility targets for project-owned code (BARR-C:2018 alignment).
# Never apply globally; link explicitly to self-written targets only.
option(ENABLE_WERROR "Treat compiler warnings as errors on project targets" OFF)
set(KEEL_STACK_USAGE_LIMIT "" CACHE STRING "Optional per-function stack usage limit override (bytes)")

# Reproducible build path mapping (strips host absolute paths from __FILE__ & debug info).
add_library(keel_repro_flags INTERFACE)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(keel_repro_flags INTERFACE
        $<$<COMPILE_LANGUAGE:C,CXX>:-fmacro-prefix-map=${CMAKE_SOURCE_DIR}=.>
        -fdebug-prefix-map=${CMAKE_SOURCE_DIR}=.
        $<$<COMPILE_LANGUAGE:C,CXX>:-fmacro-prefix-map=${CMAKE_BINARY_DIR}=.>
        -fdebug-prefix-map=${CMAKE_BINARY_DIR}=.
        $<$<COMPILE_LANG_AND_ID:C,GNU>:-fstack-usage>
        $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fstack-usage>
    )
endif()

add_library(project_warnings INTERFACE)
add_library(project_base_stack_limit INTERFACE)
add_library(project_task_stack_limit INTERFACE)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(project_warnings INTERFACE
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wall>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wextra>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wshadow>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wundef>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wdouble-promotion>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wformat=2>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wnull-dereference>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wswitch-default>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wsign-compare>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wcast-qual>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wwrite-strings>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wredundant-decls>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wpointer-arith>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wfloat-equal>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wvla>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Wshift-negative-value>
        $<$<COMPILE_LANGUAGE:C,CXX>:-Werror=return-type>
        # C-only flags isolated so C++ upper-layer targets can safely link project_warnings
        $<$<COMPILE_LANGUAGE:C>:-Wstrict-prototypes>
        $<$<COMPILE_LANGUAGE:C>:-Wmissing-prototypes>
        $<$<COMPILE_LANGUAGE:C>:-Wnested-externs>
        $<$<COMPILE_LANGUAGE:C>:-Werror=implicit-function-declaration>
        $<$<COMPILE_LANG_AND_ID:C,GNU>:-Wcast-align=strict>
        $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-Wcast-align=strict>
        $<$<COMPILE_LANG_AND_ID:C,GNU>:-Wlogical-op>
        $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-Wlogical-op>
        $<$<COMPILE_LANG_AND_ID:C,GNU>:-Wduplicated-cond>
        $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-Wduplicated-cond>
        $<$<COMPILE_LANG_AND_ID:C,GNU>:-Wshift-overflow=2>
        $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-Wshift-overflow=2>
        $<$<COMPILE_LANG_AND_ID:C,Clang>:-Wcast-align>
        $<$<COMPILE_LANG_AND_ID:CXX,Clang>:-Wcast-align>
        $<$<COMPILE_LANG_AND_ID:C,Clang>:-Wshift-sign-overflow>
        $<$<COMPILE_LANG_AND_ID:CXX,Clang>:-Wshift-sign-overflow>
    )
    if(NOT DEFINED KEEL_SANITIZER OR KEEL_SANITIZER STREQUAL "none")
        if(CMAKE_CROSSCOMPILING)
            set(_keel_task_lim "320")
            if(DEFINED KEEL_TARGET_STACK_LIMIT AND NOT "${KEEL_TARGET_STACK_LIMIT}" STREQUAL "")
                set(_keel_task_lim "${KEEL_TARGET_STACK_LIMIT}")
            elseif(NOT "${KEEL_STACK_USAGE_LIMIT}" STREQUAL "")
                set(_keel_task_lim "${KEEL_STACK_USAGE_LIMIT}")
            endif()
            set(_keel_base_lim "320")
            if(_keel_task_lim LESS 320)
                set(_keel_base_lim "${_keel_task_lim}")
            endif()
            math(EXPR _keel_task_dbg "${_keel_task_lim} * 2")
            math(EXPR _keel_base_dbg "${_keel_base_lim} * 2")
            foreach(_lang C CXX)
                target_compile_options(project_base_stack_limit INTERFACE
                    $<$<COMPILE_LANG_AND_ID:${_lang},GNU>:$<$<CONFIG:Debug>:-Werror=stack-usage=${_keel_base_dbg}>>
                    $<$<COMPILE_LANG_AND_ID:${_lang},GNU>:$<$<NOT:$<CONFIG:Debug>>:-Werror=stack-usage=${_keel_base_lim}>>
                )
                target_compile_options(project_task_stack_limit INTERFACE
                    $<$<COMPILE_LANG_AND_ID:${_lang},GNU>:$<$<CONFIG:Debug>:-Werror=stack-usage=${_keel_task_dbg}>>
                    $<$<COMPILE_LANG_AND_ID:${_lang},GNU>:$<$<NOT:$<CONFIG:Debug>>:-Werror=stack-usage=${_keel_task_lim}>>
                )
            endforeach()
        endif()
    endif()
    if(ENABLE_WERROR)
        target_compile_options(project_warnings INTERFACE $<$<COMPILE_LANGUAGE:C,CXX>:-Werror>)
    endif()
endif()
