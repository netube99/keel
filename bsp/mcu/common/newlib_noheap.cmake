option(KEEL_LINK_REJECT_HEAP "Reject direct malloc/calloc/realloc/free calls at link time" ON)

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
    )

    if(KEEL_LINK_REJECT_HEAP)
        target_link_options(keel_newlib_noheap INTERFACE
            -Wl,--wrap=malloc
            -Wl,--wrap=calloc
            -Wl,--wrap=realloc
            -Wl,--wrap=free
        )
    endif()
endif()
