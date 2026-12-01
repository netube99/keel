add_executable(keel_unit_tests
    test_unit.c
)

target_link_libraries(keel_unit_tests
    PRIVATE
        project_warnings
        keel_mcu
        ${BOARD_RTOS_LIBS}
        keel_middleware
        keel_drivers
        keel_hal
        keel_core
)

add_test(NAME unit_tests COMMAND keel_unit_tests)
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
