# Host contract and reference-module tests specific to targets/demo_app

add_executable(keel_demo_app_contract_tests
    ${CMAKE_SOURCE_DIR}/tests/test_demo_app_contract.c
    ${KEEL_TARGET_DIR}/demo_app_common.c
)

target_link_libraries(keel_demo_app_contract_tests
    PRIVATE
        project_warnings
        keel_arch_flags
        keel_target_policy
        keel_mcu
        ${BOARD_RTOS_LIBS}
        keel_core
)

add_test(NAME demo_app_contract_tests COMMAND keel_demo_app_contract_tests)

add_executable(keel_demo_modules_tests
    ${CMAKE_SOURCE_DIR}/tests/test_demo_modules.c
)

target_link_libraries(keel_demo_modules_tests
    PRIVATE
        project_warnings
        keel_arch_flags
        keel_mcu
        ${BOARD_RTOS_LIBS}
        keel_middleware
        keel_drivers
        keel_core
)

add_test(NAME demo_modules_tests COMMAND keel_demo_modules_tests)

add_test(NAME host_sim_valid_cycles
    COMMAND $<TARGET_FILE:firmware> --cycles=1
)
add_test(NAME host_sim_invalid_cycles
    COMMAND $<TARGET_FILE:firmware> --cycles=abc
)
set_tests_properties(host_sim_invalid_cycles PROPERTIES WILL_FAIL TRUE)
add_test(NAME host_sim_negative_cycles
    COMMAND $<TARGET_FILE:firmware> --cycles=-1
)
set_tests_properties(host_sim_negative_cycles PROPERTIES WILL_FAIL TRUE)
