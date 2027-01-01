cmake_minimum_required(VERSION 3.21)

set(KEEL_BOARD "" CACHE STRING "Board under bsp/boards/ (empty = host tests only)")
set(KEEL_TARGET "" CACHE STRING "Firmware target under targets/")
set(KEEL_TARGET_SLOT "" CACHE STRING "Optional flash slot override (e.g. BOOT, APP_A, APP_B)")
set(KEEL_TARGET_DIAG "" CACHE STRING "Optional diagnostic channel override (rtt, uart, none)")
set(KEEL_SANITIZER "none" CACHE STRING "Host sanitizer mode: none, asan, or tsan")
option(KEEL_HOST_FREERTOS "Include FreeRTOS POSIX port in host test builds" OFF)

# Upstream keel release tag this tree is based on; update only when syncing upstream.
set(KEEL_BASELINE_VERSION "v0.1.1")

project(keel VERSION 0.1.1 LANGUAGES C ASM)
add_library(keel_platform_flags INTERFACE)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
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
set(_keel_cli_slot "${KEEL_TARGET_SLOT}")
set(KEEL_TARGET_SLOT "")
set(_keel_cli_diag "${KEEL_TARGET_DIAG}")
set(KEEL_TARGET_RUNTIME "baremetal")
set(KEEL_TARGET_DIAG "rtt")
set(KEEL_TARGET_LOG_LEVEL "INFO")
set(KEEL_TARGET_LOG_LINE_SIZE "")
set(KEEL_TARGET_STACK_LIMIT "")
set(KEEL_TARGET_ASSERT_TERSE OFF)
set(_keel_log_compile_level "")

if(NOT "${KEEL_BOARD}" STREQUAL "")
    set(KEEL_TARGET_DRIVERS "")
    set(KEEL_TARGET_MIDDLEWARE "")
    set(KEEL_TARGET_BOARD_MODULES "")
    set(KEEL_TARGET_SRCS "")
    set(KEEL_TARGET_LIBS "")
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
    if(NOT "${_keel_cli_slot}" STREQUAL "")
        set(KEEL_TARGET_SLOT "${_keel_cli_slot}")
    endif()
    if(NOT "${_keel_cli_diag}" STREQUAL "")
        set(KEEL_TARGET_DIAG "${_keel_cli_diag}")
    endif()

    if(NOT KEEL_TARGET_RUNTIME STREQUAL "baremetal" AND NOT KEEL_TARGET_RUNTIME STREQUAL "freertos")
        message(FATAL_ERROR "Unsupported KEEL_TARGET_RUNTIME='${KEEL_TARGET_RUNTIME}'.")
    endif()
    if(NOT KEEL_TARGET_DIAG STREQUAL "rtt" AND NOT KEEL_TARGET_DIAG STREQUAL "uart" AND NOT KEEL_TARGET_DIAG STREQUAL "none")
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
    if(NOT "${KEEL_TARGET_LOG_LINE_SIZE}" STREQUAL "")
        target_compile_definitions(keel_target_policy INTERFACE
            KEEL_LOG_LINE_BUF_SIZE=${KEEL_TARGET_LOG_LINE_SIZE}u
        )
    endif()
endif()

if("${KEEL_BOARD}" STREQUAL "")
    add_library(keel_host_flags INTERFACE)
    target_link_libraries(keel_platform_flags INTERFACE keel_host_flags)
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
target_compile_definitions(keel_core PRIVATE KEEL_ZONE_A=1)
target_include_directories(keel_core PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(keel_core
    PUBLIC
        keel_target_policy
    PRIVATE
        project_warnings
        project_base_stack_limit
        keel_platform_flags
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(keel_core PRIVATE -Wsign-conversion)
endif()

function(keel_add_layer_library NAME LAYER ENTRIES)
    set(_srcs "")
    foreach(_e IN LISTS ENTRIES)
        set(_p "${CMAKE_SOURCE_DIR}/${LAYER}/${_e}.c")
        if(NOT EXISTS "${_p}")
            message(FATAL_ERROR "Unknown ${LAYER} source '${_e}': expected ${_p}")
        endif()
        list(APPEND _srcs "${_p}")
    endforeach()
    if(_srcs)
        add_library(${NAME} STATIC ${_srcs})
        target_link_libraries(${NAME} PUBLIC keel_core PRIVATE project_warnings keel_platform_flags)
        if(LAYER STREQUAL "drivers")
            target_link_libraries(${NAME} PRIVATE project_base_stack_limit)
            target_compile_definitions(${NAME} PRIVATE KEEL_ZONE_A=1)
        else()
            target_link_libraries(${NAME} PRIVATE project_task_stack_limit)
            if(NAME STREQUAL "keel_middleware")
                target_compile_definitions(${NAME} PRIVATE KEEL_ZONE_A=1)
            endif()
        endif()
    else()
        add_library(${NAME} INTERFACE)
        target_link_libraries(${NAME} INTERFACE keel_core)
    endif()
endfunction()

function(keel_link_layer_dep TARGET DEP)
    get_target_property(_t ${TARGET} TYPE)
    if(_t STREQUAL "INTERFACE_LIBRARY")
        target_link_libraries(${TARGET} INTERFACE ${DEP})
    else()
        target_link_libraries(${TARGET} PUBLIC ${DEP})
    endif()
endfunction()

# --- Host test-only build stops here ---
if("${KEEL_BOARD}" STREQUAL "")
    include("${CMAKE_SOURCE_DIR}/cmake/fw_meta.cmake")
    target_include_directories(keel_core PUBLIC ${FW_META_GEN_DIR})
    add_dependencies(keel_core fw_meta_update)
    enable_testing()
    add_subdirectory(tests)
    return()
endif()

# --- Firmware build ---
include("${KEEL_BOARD_DIR}/board.cmake")
target_link_libraries(keel_platform_flags INTERFACE keel_arch_flags)
include("${CMAKE_SOURCE_DIR}/cmake/fw_meta.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/firmware.cmake")

target_include_directories(keel_core PUBLIC ${FW_META_GEN_DIR})
add_dependencies(keel_core fw_meta_update)

foreach(_mod IN LISTS KEEL_TARGET_BOARD_MODULES)
    if(NOT _mod IN_LIST KEEL_BOARD_MODULE_NAMES)
        message(FATAL_ERROR "Unknown KEEL_TARGET_BOARD_MODULES entry '${_mod}' for board '${KEEL_BOARD}'.")
    endif()
    target_sources(keel_board PRIVATE "${KEEL_BOARD_DIR}/bsp_${_mod}.c")
endforeach()

set(_keel_mw_zone_a "")
set(_keel_mw_rtos "")
foreach(_entry IN LISTS KEEL_TARGET_MIDDLEWARE)
    if("${_entry}" MATCHES "^rtos/")
        if(NOT KEEL_TARGET_RUNTIME STREQUAL "freertos")
            message(FATAL_ERROR "middleware/rtos/ sources require KEEL_TARGET_RUNTIME=freertos "
                                "(layer-relative entry): ${_entry}")
        endif()
        list(APPEND _keel_mw_rtos "${_entry}")
    else()
        list(APPEND _keel_mw_zone_a "${_entry}")
    endif()
endforeach()

keel_add_layer_library(keel_drivers drivers "${KEEL_TARGET_DRIVERS}")
keel_add_layer_library(keel_middleware middleware "${_keel_mw_zone_a}")
keel_add_layer_library(keel_middleware_rtos middleware "${_keel_mw_rtos}")
keel_link_layer_dep(keel_middleware keel_drivers)
keel_link_layer_dep(keel_middleware_rtos keel_middleware)
set(_keel_rtos_lib "")
if(KEEL_TARGET_RUNTIME STREQUAL "freertos")
    if(NOT TARGET keel_rtos)
        message(FATAL_ERROR "KEEL_TARGET_RUNTIME=freertos requires board '${KEEL_BOARD}' to provide keel_rtos.")
    endif()
    keel_link_layer_dep(keel_middleware_rtos keel_rtos)
    set(_keel_rtos_lib keel_rtos)
endif()
foreach(_btgt keel_mcu keel_board ${_keel_rtos_lib})
    target_link_libraries(${_btgt} PRIVATE project_base_stack_limit)
endforeach()

set(_keel_noheap_lib "")
if(TARGET keel_newlib_noheap)
    set(_keel_noheap_lib keel_newlib_noheap)
endif()

set(_keel_target_srcs "${KEEL_TARGET_DIR}/main.c")
foreach(_src IN LISTS KEEL_TARGET_SRCS)
    if(IS_ABSOLUTE "${_src}")
        message(FATAL_ERROR "KEEL_TARGET_SRCS entries must be relative to targets/${KEEL_TARGET}/: ${_src}")
    endif()
    list(APPEND _keel_target_srcs "${KEEL_TARGET_DIR}/${_src}")
endforeach()
add_executable(firmware ${_keel_target_srcs})
if(COMMAND keel_target_configure)
    keel_target_configure()
endif()
target_link_libraries(firmware
    PRIVATE
        keel_middleware_rtos
        keel_middleware
        keel_board
        keel_drivers
        keel_mcu
        ${_keel_rtos_lib}
        ${_keel_noheap_lib}
        ${KEEL_BOARD_LINK_LIBS}
        ${KEEL_TARGET_LIBS}
        keel_core
        project_warnings
        project_task_stack_limit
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
