# Single-source-of-truth Flash/RAM memory map validator & generator (pure CMake, zero Python).
#
# Boards provide bsp/boards/<board>/memory_map.cmake declaring physical Flash/RAM bounds,
# fixed top-of-SRAM fault/handoff sizes, and optional Flash slots via keel_mem_define_slot().
# Calling keel_memory_map_resolve() validates overlap/bounds/alignment at configure time and
# emits generated/keel_memory_regions.ld + generated/keel_memory_map.h (PRIVATE to keel_board).
#
# SLOT_ID uniquely identifies each physical EXEC slot (defaults to FW_ID if omitted).
# FW_ID identifies the logical firmware role and MAY repeat across multiple EXEC slots to
# support homogenous A/B dual-slot OTA alongside heterogenous multi-firmware layouts.

set(KEEL_MEM_SLOTS "")

function(keel_mem_define_slot SLOT_NAME)
    cmake_parse_arguments(ARG "EXEC;DATA" "ORIGIN;SIZE;SLOT_ID;FW_ID" "" ${ARGN})
    if(NOT DEFINED ARG_ORIGIN OR "${ARG_ORIGIN}" STREQUAL "")
        message(FATAL_ERROR "keel_mem_define_slot(${SLOT_NAME}) requires ORIGIN")
    endif()
    if(NOT DEFINED ARG_SIZE OR "${ARG_SIZE}" STREQUAL "")
        message(FATAL_ERROR "keel_mem_define_slot(${SLOT_NAME}) requires SIZE")
    endif()
    if(ARG_EXEC AND ARG_DATA)
        message(FATAL_ERROR "keel_mem_define_slot(${SLOT_NAME}): specify only one of EXEC or DATA")
    endif()
    if(NOT ARG_EXEC AND NOT ARG_DATA)
        message(FATAL_ERROR "keel_mem_define_slot(${SLOT_NAME}): specify EXEC or DATA")
    endif()
    if("${SLOT_NAME}" STREQUAL "standalone")
        message(FATAL_ERROR "Slot name 'standalone' is reserved for full-Flash single-firmware mode")
    endif()
    if(ARG_DATA AND ((DEFINED ARG_FW_ID AND NOT "${ARG_FW_ID}" STREQUAL "") OR
                     (DEFINED ARG_SLOT_ID AND NOT "${ARG_SLOT_ID}" STREQUAL "")))
        message(FATAL_ERROR "keel_mem_define_slot(${SLOT_NAME}): DATA slot must not declare SLOT_ID or FW_ID")
    endif()

    list(FIND KEEL_MEM_SLOTS "${SLOT_NAME}" _existing_idx)
    if(NOT _existing_idx EQUAL -1)
        message(FATAL_ERROR "Duplicate memory slot '${SLOT_NAME}'")
    endif()

    set(_kind "DATA")
    if(ARG_EXEC)
        set(_kind "EXEC")
    endif()

    set(_fw_id "")
    if(DEFINED ARG_FW_ID AND NOT "${ARG_FW_ID}" STREQUAL "")
        math(EXPR _fw_id_num "${ARG_FW_ID}")
        if(_fw_id_num LESS_EQUAL 0)
            message(FATAL_ERROR "keel_mem_define_slot(${SLOT_NAME}): FW_ID must be > 0")
        endif()
        set(_fw_id "${_fw_id_num}")
    endif()

    set(_slot_id "")
    if(DEFINED ARG_SLOT_ID AND NOT "${ARG_SLOT_ID}" STREQUAL "")
        math(EXPR _slot_id_num "${ARG_SLOT_ID}")
        set(_slot_id "${_slot_id_num}")
    elseif(ARG_EXEC AND NOT "${_fw_id}" STREQUAL "")
        set(_slot_id "${_fw_id}")
    endif()
    if(NOT "${_slot_id}" STREQUAL "")
        if(_slot_id LESS_EQUAL 0 OR _slot_id GREATER 15)
            message(FATAL_ERROR
                "keel_mem_define_slot(${SLOT_NAME}): SLOT_ID (${_slot_id}) must be in [1..15] "
                "to fit 4-bit keel_boot_token_t.target_slot_id"
            )
        endif()
    endif()

    list(APPEND KEEL_MEM_SLOTS "${SLOT_NAME}")
    set(KEEL_MEM_SLOTS "${KEEL_MEM_SLOTS}" PARENT_SCOPE)
    set(KEEL_MEM_SLOT_${SLOT_NAME}_ORIGIN "${ARG_ORIGIN}" PARENT_SCOPE)
    set(KEEL_MEM_SLOT_${SLOT_NAME}_SIZE "${ARG_SIZE}" PARENT_SCOPE)
    set(KEEL_MEM_SLOT_${SLOT_NAME}_KIND "${_kind}" PARENT_SCOPE)
    set(KEEL_MEM_SLOT_${SLOT_NAME}_SLOT_ID "${_slot_id}" PARENT_SCOPE)
    set(KEEL_MEM_SLOT_${SLOT_NAME}_FW_ID "${_fw_id}" PARENT_SCOPE)
endfunction()

macro(keel_memory_map_resolve)
    set(_mem_map_file "${BOARD_DIR}/memory_map.cmake")
    if(NOT EXISTS "${_mem_map_file}")
        message(FATAL_ERROR "Board memory map not found: ${_mem_map_file}")
    endif()

    set(KEEL_MEM_SLOTS "")
    include("${_mem_map_file}")

    foreach(_req_var KEEL_PHYS_FLASH_ORIGIN KEEL_PHYS_FLASH_SIZE KEEL_PHYS_RAM_ORIGIN KEEL_PHYS_RAM_SIZE)
        if(NOT DEFINED ${_req_var} OR "${${_req_var}}" STREQUAL "")
            message(FATAL_ERROR "${_mem_map_file} must define ${_req_var}")
        endif()
    endforeach()

    if(NOT DEFINED KEEL_FLASH_PAGE_SIZE OR "${KEEL_FLASH_PAGE_SIZE}" STREQUAL "")
        set(KEEL_FLASH_PAGE_SIZE 0x00000400)
    endif()
    if(NOT DEFINED KEEL_VTOR_ALIGN OR "${KEEL_VTOR_ALIGN}" STREQUAL "")
        set(KEEL_VTOR_ALIGN 0x00000100)
    endif()
    if(NOT DEFINED KEEL_FW_INFO_OFFSET OR "${KEEL_FW_INFO_OFFSET}" STREQUAL "")
        set(KEEL_FW_INFO_OFFSET 0x00000100)
    endif()
    if(NOT DEFINED KEEL_FAULT_RAM_SIZE OR "${KEEL_FAULT_RAM_SIZE}" STREQUAL "")
        set(KEEL_FAULT_RAM_SIZE 0x00000040)
    endif()
    if(NOT DEFINED KEEL_HANDOFF_RAM_SIZE OR "${KEEL_HANDOFF_RAM_SIZE}" STREQUAL "")
        set(KEEL_HANDOFF_RAM_SIZE 0x00000080)
    endif()
    if(NOT DEFINED KEEL_TARGET_MIN_STACK_SIZE OR "${KEEL_TARGET_MIN_STACK_SIZE}" STREQUAL "")
        set(KEEL_TARGET_MIN_STACK_SIZE 0x00000800)
    endif()

    math(EXPR _phys_flash_origin "${KEEL_PHYS_FLASH_ORIGIN}")
    math(EXPR _phys_flash_size   "${KEEL_PHYS_FLASH_SIZE}")
    math(EXPR _phys_flash_end    "${_phys_flash_origin} + ${_phys_flash_size}")
    math(EXPR _flash_page_size   "${KEEL_FLASH_PAGE_SIZE}")
    math(EXPR _vtor_align        "${KEEL_VTOR_ALIGN}")
    math(EXPR _fw_info_offset    "${KEEL_FW_INFO_OFFSET}")
    math(EXPR _phys_ram_origin   "${KEEL_PHYS_RAM_ORIGIN}")
    math(EXPR _phys_ram_size     "${KEEL_PHYS_RAM_SIZE}")
    math(EXPR _fault_ram_size    "${KEEL_FAULT_RAM_SIZE}")
    math(EXPR _handoff_ram_cfg   "${KEEL_HANDOFF_RAM_SIZE}")
    math(EXPR _min_stack_size    "${KEEL_TARGET_MIN_STACK_SIZE}")

    if(_phys_flash_size LESS_EQUAL 0 OR _phys_ram_size LESS_EQUAL 0)
        message(FATAL_ERROR "${_mem_map_file}: physical Flash and RAM sizes must be > 0")
    endif()
    if(_fault_ram_size LESS 64)
        message(FATAL_ERROR "${_mem_map_file}: KEEL_FAULT_RAM_SIZE must be >= 64 bytes")
    endif()

    # Validate every declared Flash slot: bounds, page/VTOR alignment, unique SLOT_ID, and non-overlap.
    set(_checked_slots "")
    set(_checked_slot_ids "")
    foreach(_slot IN LISTS KEEL_MEM_SLOTS)
        math(EXPR _s_org "${KEEL_MEM_SLOT_${_slot}_ORIGIN}")
        math(EXPR _s_sz  "${KEEL_MEM_SLOT_${_slot}_SIZE}")
        math(EXPR _s_end "${_s_org} + ${_s_sz}")
        set(_s_kind "${KEEL_MEM_SLOT_${_slot}_KIND}")
        set(_s_slot_id "${KEEL_MEM_SLOT_${_slot}_SLOT_ID}")

        if(_s_sz LESS_EQUAL 0)
            message(FATAL_ERROR "Memory slot '${_slot}' size must be > 0")
        endif()
        if(_s_org LESS _phys_flash_origin OR _s_end GREATER _phys_flash_end)
            message(FATAL_ERROR "Memory slot '${_slot}' [${_s_org}..${_s_end}) exceeds physical Flash [${_phys_flash_origin}..${_phys_flash_end})")
        endif()

        math(EXPR _org_rem "${_s_org} % ${_flash_page_size}")
        math(EXPR _sz_rem  "${_s_sz} % ${_flash_page_size}")
        if(NOT _org_rem EQUAL 0 OR NOT _sz_rem EQUAL 0)
            message(FATAL_ERROR "Memory slot '${_slot}' must be aligned to KEEL_FLASH_PAGE_SIZE (${KEEL_FLASH_PAGE_SIZE})")
        endif()

        if(_s_kind STREQUAL "EXEC")
            math(EXPR _vtor_rem "${_s_org} % ${_vtor_align}")
            if(NOT _vtor_rem EQUAL 0)
                message(FATAL_ERROR "Executable slot '${_slot}' origin violates KEEL_VTOR_ALIGN (${KEEL_VTOR_ALIGN})")
            endif()
            if(NOT "${_s_slot_id}" STREQUAL "")
                list(FIND _checked_slot_ids "${_s_slot_id}" _sid_dup_idx)
                if(NOT _sid_dup_idx EQUAL -1)
                    message(FATAL_ERROR "Duplicate SLOT_ID '${_s_slot_id}' declared on memory slot '${_slot}'")
                endif()
                list(APPEND _checked_slot_ids "${_s_slot_id}")
            endif()
        endif()

        foreach(_prev IN LISTS _checked_slots)
            math(EXPR _p_org "${KEEL_MEM_SLOT_${_prev}_ORIGIN}")
            math(EXPR _p_end "${_p_org} + ${KEEL_MEM_SLOT_${_prev}_SIZE}")
            if(_s_org LESS _p_end AND _p_org LESS _s_end)
                message(FATAL_ERROR "Memory slots '${_prev}' and '${_slot}' overlap in Flash")
            endif()
        endforeach()
        list(APPEND _checked_slots "${_slot}")
    endforeach()

    # Resolve active slot: explicit KEEL_MEMORY_SLOT > target default > "standalone"
    set(KEEL_ACTIVE_SLOT "${KEEL_MEMORY_SLOT}")
    if("${KEEL_ACTIVE_SLOT}" STREQUAL "")
        if(DEFINED KEEL_TARGET_DEFAULT_SLOT AND NOT "${KEEL_TARGET_DEFAULT_SLOT}" STREQUAL "")
            set(KEEL_ACTIVE_SLOT "${KEEL_TARGET_DEFAULT_SLOT}")
        else()
            set(KEEL_ACTIVE_SLOT "standalone")
        endif()
    endif()

    if(KEEL_ACTIVE_SLOT STREQUAL "standalone")
        set(_active_is_standalone 1)
        set(_active_slot_id 0)
        set(_active_flash_origin ${_phys_flash_origin})
        set(_active_flash_size ${_phys_flash_size})
        set(_active_handoff_ram_size 0)
    else()
        list(FIND KEEL_MEM_SLOTS "${KEEL_ACTIVE_SLOT}" _slot_idx)
        if(_slot_idx EQUAL -1)
            message(FATAL_ERROR "Unknown KEEL_MEMORY_SLOT='${KEEL_ACTIVE_SLOT}' for board '${BOARD}'. Available slots: standalone;${KEEL_MEM_SLOTS}")
        endif()
        if(NOT KEEL_MEM_SLOT_${KEEL_ACTIVE_SLOT}_KIND STREQUAL "EXEC")
            message(FATAL_ERROR "KEEL_MEMORY_SLOT='${KEEL_ACTIVE_SLOT}' is marked DATA and cannot host an executable firmware")
        endif()
        if(DEFINED KEEL_TARGET_FW_ID
           AND NOT "${KEEL_TARGET_FW_ID}" STREQUAL ""
           AND NOT "${KEEL_TARGET_FW_ID}" STREQUAL "0"
           AND NOT "${KEEL_MEM_SLOT_${KEEL_ACTIVE_SLOT}_FW_ID}" STREQUAL ""
           AND NOT KEEL_MEM_SLOT_${KEEL_ACTIVE_SLOT}_FW_ID EQUAL KEEL_TARGET_FW_ID)
            message(FATAL_ERROR
                "Slot '${KEEL_ACTIVE_SLOT}' FW_ID (${KEEL_MEM_SLOT_${KEEL_ACTIVE_SLOT}_FW_ID}) "
                "does not match KEEL_TARGET_FW_ID (${KEEL_TARGET_FW_ID})"
            )
        endif()
        set(_active_is_standalone 0)
        if(NOT "${KEEL_MEM_SLOT_${KEEL_ACTIVE_SLOT}_SLOT_ID}" STREQUAL "")
            set(_active_slot_id "${KEEL_MEM_SLOT_${KEEL_ACTIVE_SLOT}_SLOT_ID}")
        else()
            set(_active_slot_id 0)
        endif()
        math(EXPR _active_flash_origin "${KEEL_MEM_SLOT_${KEEL_ACTIVE_SLOT}_ORIGIN}")
        math(EXPR _active_flash_size   "${KEEL_MEM_SLOT_${KEEL_ACTIVE_SLOT}_SIZE}")
        set(_active_handoff_ram_size ${_handoff_ram_cfg})
    endif()

    math(EXPR _fault_ram_origin   "${_phys_ram_origin} + ${_phys_ram_size} - ${_fault_ram_size}")
    math(EXPR _handoff_ram_origin "${_fault_ram_origin} - ${_active_handoff_ram_size}")
    math(EXPR _usable_ram_size    "${_phys_ram_size} - ${_fault_ram_size} - ${_active_handoff_ram_size}")

    if(_usable_ram_size LESS_EQUAL _min_stack_size)
        message(FATAL_ERROR "Usable RAM (${_usable_ram_size} B) is insufficient for _Min_Stack_Size (${_min_stack_size} B)")
    endif()

    math(EXPR _fault_align   "${_fault_ram_origin} % 32")
    math(EXPR _handoff_align "${_handoff_ram_origin} % 32")
    if(NOT _fault_align EQUAL 0 OR NOT _handoff_align EQUAL 0)
        message(FATAL_ERROR "Retained top-of-SRAM regions must be 32-byte aligned (D-Cache line safe)")
    endif()

    # Format hexadecimal constants cleanly for both GNU LD and C17 headers
    math(EXPR KEEL_ACTIVE_FLASH_ORIGIN   "${_active_flash_origin}"   OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR KEEL_ACTIVE_FLASH_SIZE     "${_active_flash_size}"     OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_phys_flash_origin     "${_phys_flash_origin}"     OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_phys_flash_size       "${_phys_flash_size}"       OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_flash_page_size       "${_flash_page_size}"       OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_vtor_align            "${_vtor_align}"            OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_fw_info_offset        "${_fw_info_offset}"        OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_phys_ram_origin       "${_phys_ram_origin}"       OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_phys_ram_size         "${_phys_ram_size}"         OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_usable_ram_size       "${_usable_ram_size}"       OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_fault_ram_origin      "${_fault_ram_origin}"      OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_fault_ram_size        "${_fault_ram_size}"        OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_handoff_ram_origin    "${_handoff_ram_origin}"    OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_handoff_ram_size      "${_active_handoff_ram_size}" OUTPUT_FORMAT HEXADECIMAL)
    math(EXPR _hex_min_stack_size        "${_min_stack_size}"        OUTPUT_FORMAT HEXADECIMAL)

    set(KEEL_MEM_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
    file(MAKE_DIRECTORY "${KEEL_MEM_GEN_DIR}")

    set(KEEL_MEMORY_REGIONS_LD "${KEEL_MEM_GEN_DIR}/keel_memory_regions.ld")
    file(CONFIGURE
        OUTPUT "${KEEL_MEMORY_REGIONS_LD}"
        CONTENT
"/* Auto-generated from bsp/boards/${BOARD}/memory_map.cmake (slot: ${KEEL_ACTIVE_SLOT}) */
_Min_Stack_Size         = ${_hex_min_stack_size};
_keel_vtor_align        = ${_hex_vtor_align};
_keel_fw_info_offset    = ${_hex_fw_info_offset};
_keel_phys_ram_origin   = ${_hex_phys_ram_origin};
_keel_phys_ram_size     = ${_hex_phys_ram_size};
_keel_fault_ram_origin  = ${_hex_fault_ram_origin};
_keel_fault_ram_size    = ${_hex_fault_ram_size};
_keel_handoff_ram_origin = ${_hex_handoff_ram_origin};
_keel_handoff_ram_size   = ${_hex_handoff_ram_size};

MEMORY
{
  FLASH       (rx)  : ORIGIN = ${KEEL_ACTIVE_FLASH_ORIGIN}, LENGTH = ${KEEL_ACTIVE_FLASH_SIZE}
  RAM         (xrw) : ORIGIN = ${_hex_phys_ram_origin}, LENGTH = ${_hex_usable_ram_size}
  RAM_HANDOFF (rw)  : ORIGIN = ${_hex_handoff_ram_origin}, LENGTH = ${_hex_handoff_ram_size}
  RAM_FAULT   (rw)  : ORIGIN = ${_hex_fault_ram_origin}, LENGTH = ${_hex_fault_ram_size}
}
"
        @ONLY
    )

    set(_slot_defines "")
    set(_slot_lookup_cases "")
    foreach(_slot IN LISTS KEEL_MEM_SLOTS)
        string(TOUPPER "${_slot}" _slot_upper)
        math(EXPR _h_org "${KEEL_MEM_SLOT_${_slot}_ORIGIN}" OUTPUT_FORMAT HEXADECIMAL)
        math(EXPR _h_sz  "${KEEL_MEM_SLOT_${_slot}_SIZE}"   OUTPUT_FORMAT HEXADECIMAL)
        string(APPEND _slot_defines "#define KEEL_MEM_SLOT_${_slot_upper}_ORIGIN ${_h_org}u\n")
        string(APPEND _slot_defines "#define KEEL_MEM_SLOT_${_slot_upper}_SIZE   ${_h_sz}u\n")
        set(_exp_fw_id "0")
        if(NOT "${KEEL_MEM_SLOT_${_slot}_FW_ID}" STREQUAL "")
            set(_exp_fw_id "${KEEL_MEM_SLOT_${_slot}_FW_ID}")
            string(APPEND _slot_defines "#define KEEL_MEM_SLOT_${_slot_upper}_FW_ID  ${_exp_fw_id}u\n")
        endif()
        if(NOT "${KEEL_MEM_SLOT_${_slot}_SLOT_ID}" STREQUAL "")
            set(_sid "${KEEL_MEM_SLOT_${_slot}_SLOT_ID}")
            string(APPEND _slot_defines "#define KEEL_MEM_SLOT_${_slot_upper}_ID     ${_sid}u\n")
            string(APPEND _slot_lookup_cases
                "        case ${_sid}u: \\\n"
                "            *(out_origin_ptr) = ${_h_org}u; \\\n"
                "            *(out_size_ptr) = ${_h_sz}u; \\\n"
                "            *(out_fw_id_ptr) = ${_exp_fw_id}u; \\\n"
                "            *(out_found_ptr) = true; \\\n"
                "            break; \\\n"
            )
        endif()
    endforeach()

    set(KEEL_MEMORY_MAP_H "${KEEL_MEM_GEN_DIR}/keel_memory_map.h")
    file(CONFIGURE
        OUTPUT "${KEEL_MEMORY_MAP_H}"
        CONTENT
"#ifndef KEEL_MEMORY_MAP_H
#define KEEL_MEMORY_MAP_H

/* Auto-generated from bsp/boards/${BOARD}/memory_map.cmake (PRIVATE to keel_board) */
#define KEEL_MEM_ACTIVE_SLOT_NAME     \"${KEEL_ACTIVE_SLOT}\"
#define KEEL_MEM_ACTIVE_SLOT_ID       ${_active_slot_id}u
#define KEEL_MEM_ACTIVE_IS_STANDALONE ${_active_is_standalone}u
#define KEEL_MEM_PHYS_FLASH_ORIGIN    ${_hex_phys_flash_origin}u
#define KEEL_MEM_PHYS_FLASH_SIZE      ${_hex_phys_flash_size}u
#define KEEL_MEM_FLASH_PAGE_SIZE      ${_hex_flash_page_size}u
#define KEEL_MEM_VTOR_ALIGN           ${_hex_vtor_align}u
#define KEEL_MEM_FW_INFO_OFFSET       ${_hex_fw_info_offset}u
#define KEEL_MEM_ACTIVE_FLASH_ORIGIN  ${KEEL_ACTIVE_FLASH_ORIGIN}u
#define KEEL_MEM_ACTIVE_FLASH_SIZE    ${KEEL_ACTIVE_FLASH_SIZE}u
#define KEEL_MEM_PHYS_RAM_ORIGIN      ${_hex_phys_ram_origin}u
#define KEEL_MEM_PHYS_RAM_SIZE        ${_hex_phys_ram_size}u
#define KEEL_MEM_USABLE_RAM_SIZE      ${_hex_usable_ram_size}u
#define KEEL_MEM_FAULT_RAM_ORIGIN     ${_hex_fault_ram_origin}u
#define KEEL_MEM_FAULT_RAM_SIZE       ${_hex_fault_ram_size}u
#define KEEL_MEM_HANDOFF_RAM_ORIGIN   ${_hex_handoff_ram_origin}u
#define KEEL_MEM_HANDOFF_RAM_SIZE     ${_hex_handoff_ram_size}u

${_slot_defines}
#define KEEL_MEM_LOOKUP_EXEC_SLOT(slot_id_val, out_origin_ptr, out_size_ptr, out_fw_id_ptr, out_found_ptr) \\
    do \\
    { \\
        *(out_origin_ptr) = 0u; \\
        *(out_size_ptr) = 0u; \\
        *(out_fw_id_ptr) = 0u; \\
        *(out_found_ptr) = false; \\
        switch (slot_id_val) \\
        { \\
${_slot_lookup_cases}        default: \\
            break; \\
        } \\
    } while (0)

#endif /* KEEL_MEMORY_MAP_H */
"
        @ONLY
    )
endmacro()
