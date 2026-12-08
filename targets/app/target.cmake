# Primary application target (default: standalone single-firmware at Flash base)

set(KEEL_TARGET_VERSION "0.2.0")
set(KEEL_TARGET_FW_ID 2)
set(KEEL_TARGET_DEFAULT_SLOT "standalone")
set(KEEL_TARGET_DEFAULT_OSAL "baremetal")
set(KEEL_TARGET_ALLOWED_OSAL "baremetal" "freertos")
set(KEEL_TARGET_DEFAULT_DIAG "uart")
set(KEEL_TARGET_USE_DRIVERS ON)
set(KEEL_TARGET_USE_MIDDLEWARE ON)
set(KEEL_TARGET_MIN_STACK_SIZE 0x00000800)
set(KEEL_BOARD_MODULES diag led stage_default)

if(KEEL_OSAL_BACKEND STREQUAL "freertos")
    set(KEEL_TARGET_SRCS
        "${KEEL_TARGET_DIR}/app_common.c"
        "${KEEL_TARGET_DIR}/app_freertos.c"
    )
else()
    set(KEEL_TARGET_SRCS
        "${KEEL_TARGET_DIR}/app_common.c"
        "${KEEL_TARGET_DIR}/app.c"
    )
endif()
