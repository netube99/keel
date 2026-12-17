cmake_minimum_required(VERSION 3.21)

set(KEEL_BOARD "" CACHE STRING "Board under bsp/boards/ (empty = host tests only)")
set(KEEL_TARGET "" CACHE STRING "Firmware target under targets/")
set(KEEL_SANITIZER "none" CACHE STRING "Host sanitizer mode: none, asan, or tsan")
option(KEEL_HOST_FREERTOS "Include FreeRTOS POSIX port in host test builds" OFF)

project(keel VERSION 0.3.0 LANGUAGES C ASM)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT KEEL_SANITIZER STREQUAL "none"
   AND NOT KEEL_SANITIZER STREQUAL "asan"
   AND NOT KEEL_SANITIZER STREQUAL "tsan")
    message(FATAL_ERROR "Unsupported KEEL_SANITIZER='${KEEL_SANITIZER}'.")
endif()
if(NOT "${KEEL_BOARD}" STREQUAL "" AND NOT KEEL_SANITIZER STREQUAL "none")
    message(FATAL_ERROR "KEEL_SANITIZER is only supported for host (KEEL_BOARD empty) builds.")
endif()

# --- Firmware target declaration (loaded before warnings so stack limit is known) ---
set(KEEL_TARGET_VERSION "")
set(KEEL_TARGET_SLOT "")
set(KEEL_TARGET_RUNTIME "baremetal")
set(KEEL_TARGET_DIAG "uart")
set(KEEL_TARGET_LOG_LEVEL "INFO")
set(KEEL_TARGET_STACK_LIMIT "")
set(KEEL_TARGET_ASSERT_TERSE OFF)
set(_keel_log_compile_level "")

if(NOT "${KEEL_BOARD}" STREQUAL "")
    set(KEEL_TARGET_DRIVERS "")
    set(KEEL_TARGET_MIDDLEWARE "")
    set(KEEL_TARGET_BOARD_MODULES "")
    set(KEEL_TARGET_SRCS "")
    set(KEEL_BOARD_DIR "${CMAKE_SOURCE_DIR}/bsp/boards/${KEEL_BOARD}")
    if(NOT EXISTS "${KEEL_BOARD_DIR}/board.cmake")
        message(FATAL_ERROR "Unknown KEEL_BOARD='${KEEL_BOARD}'. Expected ${KEEL_BOARD_DIR}/board.cmake")
    endif()
    if("${KEEL_TARGET}" STREQUAL "")
        message(FATAL_ERROR "KEEL_TARGET is required for firmware builds (e.g. -DKEEL_TARGET=<name>).")
    endif()
    set(KEEL_TARGET_DIR "${CMAKE_SOURCE_DIR}/targets/${KEEL_TARGET}")
    if(NOT EXISTS "${KEEL_TARGET_DIR}/target.cmake")
        message(FATAL_ERROR "Unknown KEEL_TARGET='${KEEL_TARGET}'. Expected ${KEEL_TARGET_DIR}/target.cmake")
    endif()
    include("${KEEL_TARGET_DIR}/target.cmake")

    if(NOT KEEL_TARGET_RUNTIME STREQUAL "baremetal" AND NOT KEEL_TARGET_RUNTIME STREQUAL "freertos")
        message(FATAL_ERROR "Unsupported KEEL_TARGET_RUNTIME='${KEEL_TARGET_RUNTIME}'.")
    endif()
    if(NOT KEEL_TARGET_DIAG STREQUAL "uart" AND NOT KEEL_TARGET_DIAG STREQUAL "rtt"
       AND NOT KEEL_TARGET_DIAG STREQUAL "both" AND NOT KEEL_TARGET_DIAG STREQUAL "none")
        message(FATAL_ERROR "Unsupported KEEL_TARGET_DIAG='${KEEL_TARGET_DIAG}'.")
    endif()
    if(NOT "${KEEL_TARGET_SLOT}" STREQUAL "" AND NOT KEEL_TARGET_SLOT MATCHES "^[A-Z0-9_]+$")
        message(FATAL_ERROR "Invalid KEEL_TARGET_SLOT='${KEEL_TARGET_SLOT}'.")
    endif()
    string(TOUPPER "${KEEL_TARGET_LOG_LEVEL}" KEEL_TARGET_LOG_LEVEL)
    if(KEEL_TARGET_LOG_LEVEL STREQUAL "NONE")
        set(_keel_log_compile_level "(-1)")
    elseif(KEEL_TARGET_LOG_LEVEL STREQUAL "ERROR")
        set(_keel_log_compile_level "0")
    elseif(KEEL_TARGET_LOG_LEVEL STREQUAL "WARN")
        set(_keel_log_compile_level "1")
    elseif(KEEL_TARGET_LOG_LEVEL STREQUAL "INFO")
        set(_keel_log_compile_level "2")
    elseif(KEEL_TARGET_LOG_LEVEL STREQUAL "DEBUG")
        set(_keel_log_compile_level "3")
    else()
        message(FATAL_ERROR "Unsupported KEEL_TARGET_LOG_LEVEL='${KEEL_TARGET_LOG_LEVEL}'.")
    endif()
    if(KEEL_TARGET_LOG_LEVEL STREQUAL "NONE" AND NOT KEEL_TARGET_DIAG STREQUAL "none")
        message(FATAL_ERROR "KEEL_TARGET_LOG_LEVEL=NONE requires KEEL_TARGET_DIAG=none.")
    endif()
endif()

include("${CMAKE_SOURCE_DIR}/cmake/warnings.cmake")

# Target-scoped policy applied to all self-owned firmware libraries through keel_core.
add_library(keel_target_policy INTERFACE)
if(NOT "${KEEL_BOARD}" STREQUAL "")
    target_compile_definitions(keel_target_policy INTERFACE
        KEEL_LOG_COMPILE_LEVEL=${_keel_log_compile_level}
    )
    if(NOT "${KEEL_TARGET_SLOT}" STREQUAL "")
        target_compile_definitions(keel_target_policy INTERFACE
            KEEL_TARGET_SLOT=${KEEL_TARGET_SLOT}
            KEEL_TARGET_SLOT_${KEEL_TARGET_SLOT}=1
        )
    endif()
    if(KEEL_TARGET_ASSERT_TERSE)
        target_compile_definitions(keel_target_policy INTERFACE KEEL_ASSERT_TERSE=1)
    endif()
    if(KEEL_TARGET_RUNTIME STREQUAL "freertos")
        target_compile_definitions(keel_target_policy INTERFACE KEEL_USE_FREERTOS=1)
    endif()
endif()

if("${KEEL_BOARD}" STREQUAL "")
    add_library(keel_host_flags INTERFACE)
    target_compile_definitions(keel_host_flags INTERFACE _POSIX_C_SOURCE=200809L)
    target_link_libraries(keel_host_flags INTERFACE keel_repro_flags)
    if(KEEL_SANITIZER STREQUAL "asan")
        target_compile_options(keel_host_flags INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(keel_host_flags INTERFACE -fsanitize=address,undefined)
        target_compile_definitions(keel_host_flags INTERFACE KEEL_SANITIZER_ASAN=1)
    elseif(KEEL_SANITIZER STREQUAL "tsan")
        target_compile_options(keel_host_flags INTERFACE -fsanitize=thread -fno-omit-frame-pointer)
        target_link_options(keel_host_flags INTERFACE -fsanitize=thread)
        target_compile_definitions(keel_host_flags INTERFACE KEEL_SANITIZER_TSAN=1)
    endif()
endif()

# --- core: OS/ISA-agnostic Zone A primitives ---
set(KEEL_CORE_SRCS
    core/crc.c
    core/err.c
    core/fw_info.c
    core/reset.c
    core/ringbuf.c
)
if(NOT "${KEEL_TARGET_LOG_LEVEL}" STREQUAL "NONE")
    list(APPEND KEEL_CORE_SRCS core/log.c)
endif()

add_library(keel_core STATIC ${KEEL_CORE_SRCS})
target_include_directories(keel_core PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(keel_core
    PUBLIC
        keel_target_policy
    PRIVATE
        project_warnings
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(keel_core PRIVATE -Wsign-conversion)
endif()
if("${KEEL_BOARD}" STREQUAL "")
    target_link_libraries(keel_core PRIVATE keel_host_flags)
endif()

function(keel_add_layer_library NAME LAYER ENTRIES)
    set(_srcs "")
    foreach(_e IN LISTS ENTRIES)
        if(IS_ABSOLUTE "${_e}")
            set(_p "${_e}")
        else()
            set(_p "${CMAKE_SOURCE_DIR}/${LAYER}/${_e}.c")
        endif()
        if(NOT EXISTS "${_p}")
            message(FATAL_ERROR "Unknown ${LAYER} source '${_e}': expected ${_p}")
        endif()
        list(APPEND _srcs "${_p}")
    endforeach()
    if(_srcs)
        add_library(${NAME} STATIC ${_srcs})
        target_link_libraries(${NAME} PUBLIC keel_core PRIVATE project_warnings)
        if(TARGET keel_arch_flags)
            target_link_libraries(${NAME} PRIVATE keel_arch_flags)
        endif()
        if(TARGET keel_host_flags)
            target_link_libraries(${NAME} PRIVATE keel_host_flags)
        endif()
    else()
        add_library(${NAME} INTERFACE)
        target_link_libraries(${NAME} INTERFACE keel_core)
    endif()
endfunction()

function(keel_link_middleware_drivers)
    get_target_property(_mw_type keel_middleware TYPE)
    if(_mw_type STREQUAL "INTERFACE_LIBRARY")
        target_link_libraries(keel_middleware INTERFACE keel_drivers)
    else()
        target_link_libraries(keel_middleware PUBLIC keel_drivers)
    endif()
endfunction()

# --- Host test-only build stops here ---
if("${KEEL_BOARD}" STREQUAL "")
    include("${CMAKE_SOURCE_DIR}/cmake/fw_meta.cmake")
    target_include_directories(keel_core PUBLIC ${FW_META_GEN_DIR})
    add_dependencies(keel_core fw_meta_update)
    if(NOT KEEL_HOST_FREERTOS)
        foreach(_entry IN LISTS KEEL_TARGET_MIDDLEWARE)
            if("${_entry}" MATCHES "^rtos/")
                message(FATAL_ERROR "middleware/rtos/ sources require KEEL_HOST_FREERTOS=ON "
                                    "(layer-relative entry): ${_entry}")
            endif()
        endforeach()
    endif()
    keel_add_layer_library(keel_drivers drivers "${KEEL_TARGET_DRIVERS}")
    keel_add_layer_library(keel_middleware middleware "${KEEL_TARGET_MIDDLEWARE}")
    keel_link_middleware_drivers()
    enable_testing()
    add_subdirectory(tests)
    return()
endif()

# --- Firmware build ---
include("${KEEL_BOARD_DIR}/board.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/fw_meta.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/firmware.cmake")

target_link_libraries(keel_core PRIVATE keel_arch_flags)
target_include_directories(keel_core PUBLIC ${FW_META_GEN_DIR})
add_dependencies(keel_core fw_meta_update)

foreach(_mod IN LISTS KEEL_TARGET_BOARD_MODULES)
    if(NOT _mod IN_LIST KEEL_BOARD_MODULE_NAMES)
        message(FATAL_ERROR "Unknown KEEL_TARGET_BOARD_MODULES entry '${_mod}' for board '${KEEL_BOARD}'.")
    endif()
    target_sources(keel_board PRIVATE "${KEEL_BOARD_DIR}/bsp_${_mod}.c")
endforeach()

if(NOT KEEL_TARGET_RUNTIME STREQUAL "freertos")
    foreach(_entry IN LISTS KEEL_TARGET_MIDDLEWARE)
        if("${_entry}" MATCHES "^rtos/")
            message(FATAL_ERROR "middleware/rtos/ sources require KEEL_TARGET_RUNTIME=freertos "
                                "(layer-relative entry): ${_entry}")
        endif()
    endforeach()
endif()

keel_add_layer_library(keel_drivers drivers "${KEEL_TARGET_DRIVERS}")
keel_add_layer_library(keel_middleware middleware "${KEEL_TARGET_MIDDLEWARE}")
keel_link_middleware_drivers()
if(KEEL_TARGET_RUNTIME STREQUAL "freertos" AND TARGET freertos_kernel)
    get_target_property(_keel_mw_type keel_middleware TYPE)
    if(_keel_mw_type STREQUAL "INTERFACE_LIBRARY")
        target_link_libraries(keel_middleware INTERFACE freertos_kernel)
    else()
        target_link_libraries(keel_middleware PRIVATE freertos_kernel)
    endif()
endif()

add_executable(firmware "${KEEL_TARGET_DIR}/main.c" ${KEEL_TARGET_SRCS})
target_link_libraries(firmware
    PRIVATE
        keel_drivers
        keel_middleware
        keel_board
        keel_mcu
        ${KEEL_BOARD_LINK_LIBS}
        keel_core
        project_warnings
        keel_arch_flags
)

keel_preprocess_ld(KEEL_BOARD_LD "${KEEL_BOARD_LD_SRC}")
target_link_options(firmware PRIVATE
    "-T${KEEL_BOARD_LD}"
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/firmware.map"
    "-Wl,-u,keel_fw_info_get"
)
set_property(TARGET firmware APPEND PROPERTY LINK_DEPENDS "${KEEL_BOARD_LD}")
add_dependencies(firmware keel_ld)
keel_firmware_artifacts(firmware)
if(COMMAND keel_board_add_flash_target)
    keel_board_add_flash_target(firmware)
endif()
