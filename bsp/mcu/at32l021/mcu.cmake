add_compile_definitions(
    AT32L021C8T7
    USE_STDPERIPH_DRIVER
)

add_compile_options(
    -mcpu=cortex-m0plus
    -mthumb
    -ffunction-sections
    -fdata-sections
    -g3
)

set(AT32L021_SDK_DIR "${CMAKE_SOURCE_DIR}/third_party/at32l021_sdk")
set(AT32L021_CMSIS_DIR "${AT32L021_SDK_DIR}/libraries/cmsis/cm0plus")
set(AT32L021_DRV_DIR "${AT32L021_SDK_DIR}/libraries/drivers")

add_library(at32l021_sdk STATIC
    ${AT32L021_CMSIS_DIR}/device_support/system_at32l021.c
    ${AT32L021_DRV_DIR}/src/at32l021_crm.c
    ${AT32L021_DRV_DIR}/src/at32l021_flash.c
    ${AT32L021_DRV_DIR}/src/at32l021_gpio.c
    ${AT32L021_DRV_DIR}/src/at32l021_misc.c
    ${AT32L021_DRV_DIR}/src/at32l021_pwc.c
    ${AT32L021_DRV_DIR}/src/at32l021_usart.c
    ${AT32L021_DRV_DIR}/src/at32l021_wdt.c
)

target_include_directories(at32l021_sdk
    SYSTEM PUBLIC
        ${AT32L021_CMSIS_DIR}/core_support
        ${AT32L021_CMSIS_DIR}/device_support
        ${AT32L021_DRV_DIR}/inc
)

# Board provides at32l021_conf.h for the AT32 SDK
target_include_directories(at32l021_sdk
    PUBLIC
        ${BOARD_DIR}
)

target_compile_options(at32l021_sdk PRIVATE -w)

add_library(keel_mcu OBJECT
    ${CMAKE_CURRENT_LIST_DIR}/clock.c
    ${CMAKE_CURRENT_LIST_DIR}/gpio.c
    ${CMAKE_CURRENT_LIST_DIR}/time.c
    ${CMAKE_CURRENT_LIST_DIR}/uart.c
    ${CMAKE_CURRENT_LIST_DIR}/osal_port.c
    ${AT32L021_CMSIS_DIR}/device_support/startup/gcc/startup_at32l021.s
)

target_include_directories(keel_mcu
    PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}
)

target_link_libraries(keel_mcu
    PUBLIC
        at32l021_sdk
        keel_hal
        keel_core
    PRIVATE
        project_warnings
)
