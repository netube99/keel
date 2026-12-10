# Host lifecycle tests specific to targets/demo_boot

add_executable(keel_demo_boot_lifecycle_tests
    ${CMAKE_SOURCE_DIR}/tests/test_demo_boot_lifecycle.c
    ${KEEL_TARGET_DIR}/demo_boot_main.c
)

target_link_libraries(keel_demo_boot_lifecycle_tests
    PRIVATE
        project_warnings
        keel_arch_flags
        keel_target_policy
        keel_board
        keel_mcu
        keel_core
)

add_test(NAME demo_boot_lifecycle_tests COMMAND keel_demo_boot_lifecycle_tests)
