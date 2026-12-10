cmake_minimum_required(VERSION 3.21)

set(BOARD "host_sim" CACHE STRING "Target board name under bsp/boards/")
set(BOARD_REV "" CACHE STRING "Target PCB revision (e.g. 1_0)")
set(KEEL_TARGET "" CACHE STRING "Firmware target under targets/ (auto-selected from non-demo targets if omitted)")
set(KEEL_MEMORY_SLOT "" CACHE STRING "Flash slot override (empty=target default, or 'standalone')")
set(KEEL_OSAL_BACKEND "" CACHE STRING "OSAL backend override: empty(target default), baremetal, or freertos")
set(KEEL_DIAG_BACKEND "" CACHE STRING "Diagnostic backend override: empty(target default), uart, rtt, or both")
set(KEEL_SANITIZER "none" CACHE STRING "Host sanitizer mode: none, asan, or tsan")
option(ENABLE_COVERAGE "Enable GCC/Clang --coverage instrumentation on host_sim self-owned targets" OFF)

if(NOT KEEL_SANITIZER STREQUAL "none"
   AND NOT KEEL_SANITIZER STREQUAL "asan"
   AND NOT KEEL_SANITIZER STREQUAL "tsan")
    message(FATAL_ERROR "Unsupported KEEL_SANITIZER='${KEEL_SANITIZER}'. Expected 'none', 'asan', or 'tsan'.")
endif()

project(keel VERSION 0.2.0 LANGUAGES C ASM)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Auto-resolve KEEL_TARGET from non-demo product targets only; demo_* targets require explicit selection.
if("${KEEL_TARGET}" STREQUAL "")
    file(GLOB _target_entries LIST_DIRECTORIES true "${CMAKE_SOURCE_DIR}/targets/*")
    set(_product_targets "")
    set(_demo_targets "")
    foreach(_entry IN LISTS _target_entries)
        if(IS_DIRECTORY "${_entry}" AND EXISTS "${_entry}/target.cmake")
            get_filename_component(_tname "${_entry}" NAME)
            if(_tname MATCHES "^demo_")
                list(APPEND _demo_targets "${_tname}")
            else()
                list(APPEND _product_targets "${_tname}")
            endif()
        endif()
    endforeach()
    list(LENGTH _product_targets _prod_count)
    if(_prod_count EQUAL 1)
        list(GET _product_targets 0 KEEL_TARGET)
    elseif(EXISTS "${CMAKE_SOURCE_DIR}/targets/app/target.cmake")
        set(KEEL_TARGET "app")
    elseif(_prod_count GREATER 1)
        message(FATAL_ERROR "Specify -DKEEL_TARGET=<name>. Available product targets: ${_product_targets}")
    else()
        message(FATAL_ERROR
            "No product target found under targets/. Specify -DKEEL_TARGET=<demo_name> "
            "explicitly (available demo targets: ${_demo_targets}) or use a CMakePresets.json preset."
        )
    endif()
endif()

set(KEEL_TARGET_DIR "${CMAKE_SOURCE_DIR}/targets/${KEEL_TARGET}")
set(KEEL_TARGET_CMAKE "${KEEL_TARGET_DIR}/target.cmake")
if(NOT EXISTS "${KEEL_TARGET_CMAKE}")
    message(FATAL_ERROR "Unknown KEEL_TARGET='${KEEL_TARGET}'. Expected ${KEEL_TARGET_CMAKE}")
endif()

# Default target properties before including target.cmake
set(KEEL_TARGET_VERSION "")
set(KEEL_TARGET_FW_ID 0)
set(KEEL_TARGET_DEFAULT_SLOT "standalone")
set(KEEL_TARGET_DEFAULT_OSAL "baremetal")
set(KEEL_TARGET_ALLOWED_OSAL "baremetal" "freertos")
set(KEEL_TARGET_DEFAULT_DIAG "uart")
set(KEEL_TARGET_USE_DRIVERS ON)
set(KEEL_TARGET_USE_MIDDLEWARE ON)
set(KEEL_TARGET_DRIVERS "")
set(KEEL_TARGET_MIDDLEWARE "")
set(KEEL_TARGET_MIN_STACK_SIZE 0x00000800)
set(KEEL_TARGET_STACK_LIMIT "")
set(KEEL_TARGET_TASK_STACK_LIMIT "")
set(KEEL_TARGET_LOG_LEVEL "")
set(KEEL_BOARD_MODULES "")
set(KEEL_TARGET_SRCS "")
set(KEEL_TARGET_SRCS_BAREMETAL "")
set(KEEL_TARGET_SRCS_FREERTOS "")

# Single-pass declarative load of target properties and per-OSAL source lists.
include("${KEEL_TARGET_CMAKE}")

if("${KEEL_OSAL_BACKEND}" STREQUAL "")
    set(KEEL_OSAL_BACKEND "${KEEL_TARGET_DEFAULT_OSAL}")
endif()
if("${KEEL_DIAG_BACKEND}" STREQUAL "")
    set(KEEL_DIAG_BACKEND "${KEEL_TARGET_DEFAULT_DIAG}")
endif()

if(NOT KEEL_OSAL_BACKEND STREQUAL "baremetal" AND NOT KEEL_OSAL_BACKEND STREQUAL "freertos")
    message(FATAL_ERROR "Unsupported KEEL_OSAL_BACKEND='${KEEL_OSAL_BACKEND}'. Expected 'baremetal' or 'freertos'.")
endif()
list(FIND KEEL_TARGET_ALLOWED_OSAL "${KEEL_OSAL_BACKEND}" _osal_ok)
if(_osal_ok EQUAL -1)
    message(FATAL_ERROR "Target '${KEEL_TARGET}' forbids KEEL_OSAL_BACKEND='${KEEL_OSAL_BACKEND}' (allowed: ${KEEL_TARGET_ALLOWED_OSAL}).")
endif()

if(NOT KEEL_DIAG_BACKEND STREQUAL "uart"
   AND NOT KEEL_DIAG_BACKEND STREQUAL "rtt"
   AND NOT KEEL_DIAG_BACKEND STREQUAL "both")
    message(FATAL_ERROR "Unsupported KEEL_DIAG_BACKEND='${KEEL_DIAG_BACKEND}'. Expected 'uart', 'rtt', or 'both'.")
endif()

if(KEEL_OSAL_BACKEND STREQUAL "freertos")
    list(APPEND KEEL_TARGET_SRCS ${KEEL_TARGET_SRCS_FREERTOS})
else()
    list(APPEND KEEL_TARGET_SRCS ${KEEL_TARGET_SRCS_BAREMETAL})
endif()

set(_keel_log_compile_level "")
if(NOT "${KEEL_TARGET_LOG_LEVEL}" STREQUAL "")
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
        message(FATAL_ERROR "Unsupported KEEL_TARGET_LOG_LEVEL='${KEEL_TARGET_LOG_LEVEL}'. Expected NONE, ERROR, WARN, INFO, or DEBUG.")
    endif()
endif()
if(KEEL_TARGET_LOG_LEVEL STREQUAL "NONE" AND "diag" IN_LIST KEEL_BOARD_MODULES)
    message(FATAL_ERROR
        "Target '${KEEL_TARGET}' sets KEEL_TARGET_LOG_LEVEL='NONE' while enabling 'diag' in "
        "KEEL_BOARD_MODULES. Remove 'diag' from KEEL_BOARD_MODULES when compiling out logging."
    )
endif()

set(BOARD_CMAKE "${CMAKE_SOURCE_DIR}/bsp/boards/${BOARD}/board.cmake")
if(NOT EXISTS "${BOARD_CMAKE}")
    message(FATAL_ERROR "Unknown BOARD='${BOARD}'. Expected ${BOARD_CMAKE}")
endif()

include("${CMAKE_SOURCE_DIR}/cmake/warnings.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/keel_board_helpers.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/keel_memory_map.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/firmware_artifacts.cmake")

# Helper to resolve layer module names or relative paths cleanly without hardcoding filenames here.
function(_keel_resolve_layer_srcs OUT_VAR LAYER_DIR)
    set(_resolved "")
    foreach(_entry IN LISTS ARGN)
        if(_entry MATCHES "\\.c$")
            if(IS_ABSOLUTE "${_entry}")
                set(_path "${_entry}")
            else()
                set(_path "${CMAKE_SOURCE_DIR}/${_entry}")
            endif()
        else()
            set(_path "${CMAKE_SOURCE_DIR}/${LAYER_DIR}/${_entry}.c")
        endif()
        if(NOT EXISTS "${_path}")
            message(FATAL_ERROR "Layer source not found for '${_entry}': expected ${_path}")
        endif()
        list(APPEND _resolved "${_path}")
    endforeach()
    set(${OUT_VAR} "${_resolved}" PARENT_SCOPE)
endfunction()

# Target-wide policy INTERFACE applied uniformly to all self-owned firmware libraries.
add_library(keel_target_policy INTERFACE)
if(NOT "${_keel_log_compile_level}" STREQUAL "")
    target_compile_definitions(keel_target_policy INTERFACE KEEL_LOG_COMPILE_LEVEL=${_keel_log_compile_level})
endif()

# Board resolves memory map, defines keel_arch_flags, keel_mcu, keel_board (composed from
# KEEL_BOARD_MODULES), optional RTOS/diag libs, BOARD_MAIN_SRC, and keel_board_configure_executable().
include("${BOARD_CMAKE}")
include("${CMAKE_SOURCE_DIR}/cmake/fw_meta.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/osal_cfg.cmake")

if(BOARD STREQUAL "host_sim" AND TARGET keel_arch_flags)
    if(KEEL_SANITIZER STREQUAL "asan")
        target_compile_options(keel_arch_flags INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(keel_arch_flags INTERFACE -fsanitize=address,undefined)
        target_compile_definitions(keel_arch_flags INTERFACE KEEL_SANITIZER_ASAN=1)
    elseif(KEEL_SANITIZER STREQUAL "tsan")
        target_compile_options(keel_arch_flags INTERFACE -fsanitize=thread -fno-omit-frame-pointer)
        target_link_options(keel_arch_flags INTERFACE -fsanitize=thread)
        target_compile_definitions(keel_arch_flags INTERFACE KEEL_SANITIZER_TSAN=1)
    endif()
    if(ENABLE_COVERAGE AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(keel_target_policy INTERFACE --coverage -O0)
        target_link_options(keel_arch_flags INTERFACE --coverage)
    endif()
endif()

set(KEEL_CORE_SRCS
    core/assert.c
    core/crc.c
    core/err.c
    core/fw_info.c
    core/reset.c
    core/ringbuf.c
)
if(NOT KEEL_ACTIVE_SLOT STREQUAL "standalone" OR BOARD STREQUAL "host_sim")
    list(APPEND KEEL_CORE_SRCS core/boot_handoff.c)
endif()
if(NOT KEEL_TARGET_LOG_LEVEL STREQUAL "NONE" OR BOARD STREQUAL "host_sim")
    list(APPEND KEEL_CORE_SRCS core/log.c)
endif()
if(KEEL_OSAL_BACKEND STREQUAL "baremetal")
    list(APPEND KEEL_CORE_SRCS core/osal.c)
endif()

# Zone A (OS-agnostic): core, drivers, portable middleware never link freertos_kernel or vendor SDKs
add_library(keel_core STATIC
    ${KEEL_CORE_SRCS}
)
add_dependencies(keel_core fw_meta_update)
target_include_directories(keel_core
    PUBLIC
        ${CMAKE_SOURCE_DIR}
        ${FW_META_GEN_DIR}
        ${KEEL_OSAL_CFG_DIR}
)
target_link_libraries(keel_core
    PRIVATE
        keel_arch_flags
        project_warnings
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(keel_core PRIVATE -Wsign-conversion)
endif()

# Assemble keel_drivers strictly from target-declared KEEL_TARGET_DRIVERS (plus optional
# product-owned drivers/sources.cmake when building non-demo product targets).
set(KEEL_DRIVER_SRCS "")
if(KEEL_TARGET_USE_DRIVERS)
    if(NOT KEEL_TARGET MATCHES "^demo_" AND EXISTS "${CMAKE_SOURCE_DIR}/drivers/sources.cmake")
        include("${CMAKE_SOURCE_DIR}/drivers/sources.cmake")
    endif()
    _keel_resolve_layer_srcs(_target_driver_srcs "drivers" ${KEEL_TARGET_DRIVERS})
    list(APPEND KEEL_DRIVER_SRCS ${_target_driver_srcs})
    list(REMOVE_DUPLICATES KEEL_DRIVER_SRCS)
    if(KEEL_DRIVER_SRCS)
        add_library(keel_drivers STATIC ${KEEL_DRIVER_SRCS})
        target_link_libraries(keel_drivers
            PUBLIC
                keel_core
            PRIVATE
                keel_arch_flags
                project_warnings
        )
    else()
        add_library(keel_drivers INTERFACE)
        target_link_libraries(keel_drivers INTERFACE keel_core)
    endif()
    if(TARGET keel_board)
        target_link_libraries(keel_board PUBLIC keel_drivers)
    endif()
endif()

# Assemble keel_middleware (Zone A) and optional keel_middleware_rtos (Zone B) strictly from
# target-declared KEEL_TARGET_MIDDLEWARE (plus optional product middleware/sources.cmake).
set(KEEL_MIDDLEWARE_SRCS "")
if(KEEL_TARGET_USE_MIDDLEWARE)
    if(NOT KEEL_TARGET MATCHES "^demo_" AND EXISTS "${CMAKE_SOURCE_DIR}/middleware/sources.cmake")
        include("${CMAKE_SOURCE_DIR}/middleware/sources.cmake")
    endif()
    _keel_resolve_layer_srcs(_target_mw_srcs "middleware" ${KEEL_TARGET_MIDDLEWARE})
    list(APPEND KEEL_MIDDLEWARE_SRCS ${_target_mw_srcs})
    list(REMOVE_DUPLICATES KEEL_MIDDLEWARE_SRCS)

    set(KEEL_MIDDLEWARE_PORTABLE_SRCS "")
    set(KEEL_MIDDLEWARE_RTOS_SRCS "")
    foreach(_mw_src IN LISTS KEEL_MIDDLEWARE_SRCS)
        if(IS_ABSOLUTE "${_mw_src}")
            file(RELATIVE_PATH _mw_rel "${CMAKE_SOURCE_DIR}" "${_mw_src}")
        else()
            set(_mw_rel "${_mw_src}")
        endif()
        if(_mw_rel MATCHES "^middleware/rtos/")
            list(APPEND KEEL_MIDDLEWARE_RTOS_SRCS "${_mw_src}")
        else()
            list(APPEND KEEL_MIDDLEWARE_PORTABLE_SRCS "${_mw_src}")
        endif()
    endforeach()

    if(KEEL_MIDDLEWARE_PORTABLE_SRCS)
        add_library(keel_middleware STATIC ${KEEL_MIDDLEWARE_PORTABLE_SRCS})
        target_link_libraries(keel_middleware
            PUBLIC
                keel_core
            PRIVATE
                keel_arch_flags
                project_warnings
        )
        if(TARGET keel_drivers)
            target_link_libraries(keel_middleware PUBLIC keel_drivers)
        endif()
    else()
        add_library(keel_middleware INTERFACE)
        target_link_libraries(keel_middleware INTERFACE keel_core)
        if(TARGET keel_drivers)
            target_link_libraries(keel_middleware INTERFACE keel_drivers)
        endif()
    endif()

    if(KEEL_MIDDLEWARE_RTOS_SRCS)
        if(NOT KEEL_OSAL_BACKEND STREQUAL "freertos" OR NOT TARGET freertos_kernel)
            message(FATAL_ERROR
                "middleware/rtos/ sources require KEEL_OSAL_BACKEND='freertos' "
                "(got '${KEEL_OSAL_BACKEND}'): ${KEEL_MIDDLEWARE_RTOS_SRCS}"
            )
        endif()
        add_library(keel_middleware_rtos STATIC ${KEEL_MIDDLEWARE_RTOS_SRCS})
        target_link_libraries(keel_middleware_rtos
            PUBLIC
                keel_core
                keel_middleware
            PRIVATE
                freertos_kernel
                keel_arch_flags
                project_warnings
        )
        if(TARGET keel_drivers)
            target_link_libraries(keel_middleware_rtos PUBLIC keel_drivers)
        endif()
    endif()
endif()

# Active firmware target library
add_library(keel_target STATIC
    ${KEEL_TARGET_SRCS}
)
target_link_libraries(keel_target
    PUBLIC
        keel_core
    PRIVATE
        keel_arch_flags
        project_warnings
)
if(KEEL_TARGET_USE_DRIVERS AND TARGET keel_drivers)
    target_link_libraries(keel_target PUBLIC keel_drivers)
endif()
if(KEEL_TARGET_USE_MIDDLEWARE AND TARGET keel_middleware)
    target_link_libraries(keel_target PUBLIC keel_middleware)
endif()
if(KEEL_TARGET_USE_MIDDLEWARE AND TARGET keel_middleware_rtos)
    target_link_libraries(keel_target PUBLIC keel_middleware_rtos)
endif()
if(KEEL_OSAL_BACKEND STREQUAL "freertos" AND TARGET freertos_kernel)
    target_link_libraries(keel_target PRIVATE freertos_kernel)
endif()

# Standalone builds supply weak default keel_boot_* stubs so single-firmware boards need zero Boot code.
if(KEEL_ACTIVE_SLOT STREQUAL "standalone")
    add_library(keel_boot_weak STATIC
        bsp/keel_boot_weak.c
    )
    target_link_libraries(keel_boot_weak
        PRIVATE
            keel_core
            keel_arch_flags
            project_warnings
    )
endif()

# Firmware executable
add_executable(firmware
    ${BOARD_MAIN_SRC}
)
target_link_libraries(firmware
    PRIVATE
        keel_target
)
keel_board_configure_executable(firmware)
if(TARGET keel_boot_weak)
    target_link_libraries(firmware PRIVATE keel_boot_weak)
endif()

# Apply target policy (KEEL_LOG_COMPILE_LEVEL) uniformly across all self-owned firmware libraries.
foreach(_keel_fw_lib
    keel_core
    keel_drivers
    keel_middleware
    keel_middleware_rtos
    keel_target
    keel_mcu
    keel_board
    keel_rtos
    keel_segger_rtt
    keel_newlib_noheap
    keel_boot_weak
    firmware
)
    if(TARGET ${_keel_fw_lib})
        get_target_property(_lib_type ${_keel_fw_lib} TYPE)
        if(NOT _lib_type STREQUAL "INTERFACE_LIBRARY")
            target_link_libraries(${_keel_fw_lib} PRIVATE keel_target_policy)
        endif()
    endif()
endforeach()

if(BOARD STREQUAL "host_sim")
    enable_testing()
    add_subdirectory(tests)
endif()
