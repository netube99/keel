include(CheckLanguage)

# Pure keel core infrastructure unit tests (zero demo_* or product dependencies)
add_executable(keel_core_tests
    test_keel_core.c
)

target_link_libraries(keel_core_tests
    PRIVATE
        project_warnings
        keel_arch_flags
        keel_mcu
        ${BOARD_RTOS_LIBS}
        keel_core
)

add_test(NAME keel_core_tests COMMAND keel_core_tests)

# Real POSIX pthread concurrency stress tests (ringbuf SIZE_MAX wrap + log atomics under TSan)
if(UNIX)
    add_executable(keel_tsan_tests
        test_keel_tsan.c
    )
    target_link_libraries(keel_tsan_tests
        PRIVATE
            project_warnings
            keel_arch_flags
            keel_core
            pthread
    )
    add_test(NAME keel_tsan_tests COMMAND keel_tsan_tests)
endif()

# Target-specific host contract / lifecycle / module tests (optional per target)
if(EXISTS "${KEEL_TARGET_DIR}/tests.cmake")
    include("${KEEL_TARGET_DIR}/tests.cmake")
endif()

check_language(CXX)
if(CMAKE_CXX_COMPILER)
    enable_language(CXX)
    add_executable(keel_cpp_compat_test
        test_cpp_compat.cpp
    )
    set_target_properties(keel_cpp_compat_test PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
    )
    target_link_libraries(keel_cpp_compat_test
        PRIVATE
            project_warnings
            keel_arch_flags
            keel_mcu
            ${BOARD_RTOS_LIBS}
            keel_core
    )
    add_test(NAME cpp17_header_compat COMMAND keel_cpp_compat_test)
endif()
