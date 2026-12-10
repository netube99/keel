# Minimal baremetal reference bootloader (isolated under demo_* prefix; zero RTOS/drivers/middleware)

set(KEEL_TARGET_VERSION "1.0.0")
set(KEEL_TARGET_FW_ID 1)
set(KEEL_TARGET_DEFAULT_SLOT "boot")
set(KEEL_TARGET_DEFAULT_OSAL "baremetal")
set(KEEL_TARGET_ALLOWED_OSAL "baremetal")
set(KEEL_TARGET_DEFAULT_DIAG "uart")
set(KEEL_TARGET_USE_DRIVERS OFF)
set(KEEL_TARGET_USE_MIDDLEWARE OFF)
set(KEEL_TARGET_MIN_STACK_SIZE 0x00000400)
set(KEEL_TARGET_STACK_LIMIT 256)
set(KEEL_TARGET_LOG_LEVEL "NONE")
set(KEEL_BOARD_MODULES)

set(KEEL_TARGET_SRCS
    "${KEEL_TARGET_DIR}/demo_boot_main.c"
)
