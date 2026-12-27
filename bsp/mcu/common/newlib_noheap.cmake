if(NOT TARGET keel_newlib_noheap)
    add_library(keel_newlib_noheap OBJECT
        ${CMAKE_CURRENT_LIST_DIR}/newlib_noheap_syscalls.c
    )

    target_link_libraries(keel_newlib_noheap
        PUBLIC
            keel_core
        PRIVATE
            keel_arch_flags
            project_warnings
            project_base_stack_limit
    )

    # Wrap both direct libc heap calls and newlib reentrant (_r) variants: any heap use is a
    # link error because no __wrap_* implementation is provided.
    target_link_options(keel_newlib_noheap INTERFACE
        -Wl,--wrap=malloc
        -Wl,--wrap=calloc
        -Wl,--wrap=realloc
        -Wl,--wrap=free
        -Wl,--wrap=_malloc_r
        -Wl,--wrap=_calloc_r
        -Wl,--wrap=_realloc_r
        -Wl,--wrap=_free_r
    )
endif()
