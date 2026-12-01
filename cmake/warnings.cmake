# Scoped compiler warning target for project-owned C code (BARR-C:2018 alignment).
# Never apply globally; link explicitly to self-written targets only.

option(ENABLE_WERROR "Treat compiler warnings as errors on project targets" OFF)

add_library(project_warnings INTERFACE)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(project_warnings INTERFACE
        -Wall
        -Wextra
        -Wshadow
        -Wundef
        -Wstrict-prototypes
        -Wmissing-prototypes
        -Wdouble-promotion
        -Wformat=2
        -Wnull-dereference
        -Wswitch-default
        -Wsign-compare
        -Wcast-qual
        -Wwrite-strings
        -Wredundant-decls
        -Wnested-externs
        -Wpointer-arith
        -Wfloat-equal
        -Werror=implicit-function-declaration
        -Werror=return-type
    )
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        if(CMAKE_BUILD_TYPE STREQUAL "Debug")
            target_compile_options(project_warnings INTERFACE -Wstack-usage=640)
        else()
            target_compile_options(project_warnings INTERFACE -Wstack-usage=320)
        endif()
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
