keel_add_host_test(
    demo_zone_a_tests
    SRCS test_demo_zone_a.c
    DRIVERS demo_nor_flash
    MIDDLEWARE demo_telemetry
)

if(KEEL_HOST_FREERTOS)
    # Intentionally omits explicit FREERTOS flag to verify automatic rtos/ deduction.
    keel_add_host_test(
        demo_hub_rtos_tests
        SRCS test_demo_hub_rtos.c
        MIDDLEWARE demo_telemetry rtos/demo_hub_svc
    )
endif()
