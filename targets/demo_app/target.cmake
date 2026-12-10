# Reference application target (isolated under demo_* prefix; never auto-selected by products)

set(KEEL_TARGET_VERSION "0.2.0")
set(KEEL_TARGET_FW_ID 2)
set(KEEL_TARGET_DEFAULT_SLOT "standalone")
set(KEEL_TARGET_DEFAULT_OSAL "baremetal")
set(KEEL_TARGET_ALLOWED_OSAL "baremetal" "freertos")
set(KEEL_TARGET_DEFAULT_DIAG "uart")
set(KEEL_TARGET_USE_DRIVERS ON)
set(KEEL_TARGET_USE_MIDDLEWARE ON)
set(KEEL_TARGET_DRIVERS demo_led)
set(KEEL_TARGET_MIDDLEWARE demo_kv)
set(KEEL_TARGET_MIN_STACK_SIZE 0x00000800)
set(KEEL_BOARD_MODULES diag demo_led)

set(KEEL_TARGET_SRCS
    "${KEEL_TARGET_DIR}/demo_app_common.c"
)
set(KEEL_TARGET_SRCS_BAREMETAL
    "${KEEL_TARGET_DIR}/demo_app.c"
)
set(KEEL_TARGET_SRCS_FREERTOS
    "${KEEL_TARGET_DIR}/demo_app_freertos.c"
)
