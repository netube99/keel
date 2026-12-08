# Host lifecycle tests specific to targets/boot

add_executable(keel_boot_lifecycle_tests
    ${CMAKE_SOURCE_DIR}/tests/test_boot_lifecycle.c
    ${KEEL_TARGET_DIR}/boot_main.c
)

target_link_libraries(keel_boot_lifecycle_tests
    PRIVATE
        project_warnings
        keel_arch_flags
        keel_board
        keel_mcu
        keel_core
)

add_test(NAME boot_lifecycle_tests COMMAND keel_boot_lifecycle_tests)
