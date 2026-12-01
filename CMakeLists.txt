cmake_minimum_required(VERSION 3.21)

set(BOARD "host_sim" CACHE STRING "Target board name under bsp/boards/")
set(BOARD_REV "" CACHE STRING "Target PCB revision (e.g. 1_0)")
set(KEEL_OSAL_BACKEND "baremetal" CACHE STRING "OSAL backend: baremetal or freertos")

if(NOT KEEL_OSAL_BACKEND STREQUAL "baremetal" AND NOT KEEL_OSAL_BACKEND STREQUAL "freertos")
    message(FATAL_ERROR "Unsupported KEEL_OSAL_BACKEND='${KEEL_OSAL_BACKEND}'. Expected 'baremetal' or 'freertos'.")
endif()

project(keel LANGUAGES C ASM)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(BOARD_CMAKE "${CMAKE_SOURCE_DIR}/bsp/boards/${BOARD}/board.cmake")
if(NOT EXISTS "${BOARD_CMAKE}")
    message(FATAL_ERROR "Unknown BOARD='${BOARD}'. Expected ${BOARD_CMAKE}")
endif()

include("${CMAKE_SOURCE_DIR}/cmake/warnings.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/fw_meta.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/firmware_artifacts.cmake")

include("${BOARD_CMAKE}")

add_library(keel_core STATIC
    core/assert.c
    core/fw_info.c
    core/log.c
    core/ringbuf.c
)
add_dependencies(keel_core fw_meta_update)
target_include_directories(keel_core
    PUBLIC
        ${CMAKE_SOURCE_DIR}
        ${FW_META_GEN_DIR}
)
target_link_libraries(keel_core
    PRIVATE
        project_warnings
)

if(KEEL_OSAL_BACKEND STREQUAL "baremetal")
    add_library(keel_hal STATIC
        hal/osal.c
    )
    target_link_libraries(keel_hal
        PUBLIC
            keel_core
        PRIVATE
            project_warnings
    )
else()
    add_library(keel_hal INTERFACE)
    target_link_libraries(keel_hal
        INTERFACE
            keel_core
    )
endif()

# Zone A (OS-agnostic): core, hal, drivers, portable middleware never link freertos_kernel
add_library(keel_drivers STATIC
    drivers/led.c
)
target_link_libraries(keel_drivers
    PUBLIC
        keel_hal
        keel_core
    PRIVATE
        project_warnings
)

add_library(keel_middleware STATIC
    middleware/kv.c
)
target_link_libraries(keel_middleware
    PUBLIC
        keel_drivers
        keel_hal
        keel_core
    PRIVATE
        project_warnings
)

# Zone B (app): in FreeRTOS builds, app/ may call native FreeRTOS APIs directly
if(KEEL_OSAL_BACKEND STREQUAL "freertos" AND EXISTS "${CMAKE_SOURCE_DIR}/app/app_freertos.c")
    set(KEEL_APP_SRCS app/app_freertos.c)
else()
    set(KEEL_APP_SRCS app/app.c)
endif()

add_library(keel_app STATIC
    ${KEEL_APP_SRCS}
)
target_link_libraries(keel_app
    PUBLIC
        keel_middleware
        keel_drivers
        keel_hal
        keel_core
    PRIVATE
        project_warnings
)
if(KEEL_OSAL_BACKEND STREQUAL "freertos" AND TARGET freertos_kernel)
    target_link_libraries(keel_app
        PRIVATE
            freertos_kernel
    )
endif()

if(BOARD STREQUAL "host_sim")
    enable_testing()
    add_subdirectory(tests)
endif()
