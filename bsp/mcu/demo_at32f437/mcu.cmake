if(NOT DEFINED KEEL_MCU_PART OR "${KEEL_MCU_PART}" STREQUAL "")
    set(KEEL_MCU_PART "AT32F437ZMT7")
endif()

# Pure CPU ISA/ABI/section flags (zero vendor/SDK/RTOS macros).
if(NOT TARGET keel_arch_flags)
    add_library(keel_arch_flags INTERFACE)
    target_compile_options(keel_arch_flags INTERFACE
        -mcpu=cortex-m4
        -mthumb
        -mfpu=fpv4-sp-d16
        -mfloat-abi=hard
        -ffunction-sections
        -fdata-sections
        -g3
    )
    target_link_options(keel_arch_flags INTERFACE
        -mcpu=cortex-m4
        -mthumb
        -mfpu=fpv4-sp-d16
        -mfloat-abi=hard
        --specs=nano.specs
        -Wl,--gc-sections
        -Wl,--fatal-warnings
        -Wl,--print-memory-usage
        -Wl,--build-id=sha1
        -Wl,--wrap=SystemInit
    )
    target_link_libraries(keel_arch_flags INTERFACE keel_repro_flags)
endif()

set(AT32F437_SDK_DIR "${CMAKE_SOURCE_DIR}/third_party/at32f435_437_sdk")
set(AT32F437_CMSIS_DIR "${AT32F437_SDK_DIR}/libraries/cmsis/cm4")
set(AT32F437_DRV_DIR "${AT32F437_SDK_DIR}/libraries/drivers")

add_library(at32f435_437_sdk STATIC
    ${AT32F437_CMSIS_DIR}/device_support/system_at32f435_437.c
    ${AT32F437_DRV_DIR}/src/at32f435_437_crm.c
    ${AT32F437_DRV_DIR}/src/at32f435_437_flash.c
    ${AT32F437_DRV_DIR}/src/at32f435_437_gpio.c
    ${AT32F437_DRV_DIR}/src/at32f435_437_misc.c
    ${AT32F437_DRV_DIR}/src/at32f435_437_pwc.c
    ${AT32F437_DRV_DIR}/src/at32f435_437_usart.c
    ${AT32F437_DRV_DIR}/src/at32f435_437_wdt.c
)

target_compile_definitions(at32f435_437_sdk
    PUBLIC
        ${KEEL_MCU_PART}
        USE_STDPERIPH_DRIVER
)

target_include_directories(at32f435_437_sdk
    SYSTEM PUBLIC
        ${AT32F437_CMSIS_DIR}/core_support
        ${AT32F437_CMSIS_DIR}/device_support
        ${AT32F437_DRV_DIR}/inc
)

# Board provides at32f435_437_conf.h in cfg/sdk/ (never expose full KEEL_BOARD_DIR)
if(DEFINED KEEL_BOARD_DIR AND EXISTS "${KEEL_BOARD_DIR}/cfg/sdk")
    target_include_directories(at32f435_437_sdk
        PUBLIC
            ${KEEL_BOARD_DIR}/cfg/sdk
    )
endif()

target_compile_options(at32f435_437_sdk PRIVATE -w)
target_link_libraries(at32f435_437_sdk PRIVATE keel_arch_flags)

# Plug Cortex-M4F FreeRTOS port into freertos.cmake via its extension hook (zero infra edits).
set(KEEL_FREERTOS_PORT "ARM_CM4F")
set(KEEL_FREERTOS_PORT_SRCS
    "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel/portable/GCC/ARM_CM4F/port.c"
)
set(KEEL_FREERTOS_PORT_INC
    "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel/portable/GCC/ARM_CM4F"
)

include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/cortex_m.cmake")

add_library(keel_mcu OBJECT
    ${CMAKE_CURRENT_LIST_DIR}/clock.c
    ${CMAKE_CURRENT_LIST_DIR}/reset.c
    ${CMAKE_CURRENT_LIST_DIR}/wdt.c
    ${CMAKE_CURRENT_LIST_DIR}/uart.c
    ${AT32F437_CMSIS_DIR}/device_support/startup/gcc/startup_at32f435_437.s
)

keel_mcu_add_cortex_m(CMSIS_HEADER "at32f435_437.h")

target_include_directories(keel_mcu
    PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}
)

target_link_libraries(keel_mcu
    PUBLIC
        at32f435_437_sdk
        keel_core
    PRIVATE
        keel_arch_flags
        project_warnings
)
