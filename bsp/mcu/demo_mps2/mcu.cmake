set(_cmsis_core_inc "${CMAKE_SOURCE_DIR}/third_party/cmsis_6/CMSIS/Core/Include")
if(NOT EXISTS "${_cmsis_core_inc}/core_cm4.h")
    message(FATAL_ERROR "CMSIS_6 Core headers not found at ${_cmsis_core_inc}")
endif()

add_library(keel_cmsis_core INTERFACE)
target_include_directories(keel_cmsis_core SYSTEM INTERFACE "${_cmsis_core_inc}")

add_library(keel_arch_flags INTERFACE)
set(_arch_cpu -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
target_compile_options(keel_arch_flags INTERFACE
    ${_arch_cpu}
    -ffunction-sections
    -fdata-sections
)
target_link_options(keel_arch_flags INTERFACE
    ${_arch_cpu}
    --specs=nano.specs
    --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,--fatal-warnings
    -Wl,--print-memory-usage
    -Wl,--build-id=sha1
)
target_link_libraries(keel_arch_flags INTERFACE keel_repro_flags)

add_library(keel_mcu OBJECT
    "${CMAKE_CURRENT_LIST_DIR}/startup.c"
    "${CMAKE_CURRENT_LIST_DIR}/mcu.c"
)
target_include_directories(keel_mcu PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(keel_mcu
    PUBLIC
        keel_cmsis_core
        keel_core
    PRIVATE
        keel_arch_flags
        project_warnings
)

include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/cortex_m.cmake")
keel_mcu_add_cortex_m(CMSIS_HEADER "mps2_an386.h")

include("${CMAKE_SOURCE_DIR}/bsp/mcu/common/newlib_noheap.cmake")

if(KEEL_TARGET_RUNTIME STREQUAL "freertos")
    include("${CMAKE_SOURCE_DIR}/bsp/rtos/freertos/freertos.cmake")
    set(_freertos_cm4f_dir "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel/portable/GCC/ARM_CM4F")
    keel_freertos_add_port(
        SRCS "${_freertos_cm4f_dir}/port.c"
        INC "${_freertos_cm4f_dir}"
    )
endif()
