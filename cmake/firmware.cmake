# Firmware linker-script preprocessing, output artifacts, and optional flashing helpers.
# Preprocess a board.ld.S into a native linker script with DEPFILE dependency tracking.
function(keel_preprocess_ld OUT_VAR SRC)
    get_filename_component(_base "${SRC}" NAME_WE)
    set(_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
    file(MAKE_DIRECTORY "${_gen_dir}")
    set(_out "${_gen_dir}/${_base}.ld")
    set(_dep "${_out}.d")
    set(_defs -D__LINKER__)
    if(NOT "${KEEL_TARGET_SLOT}" STREQUAL "")
        list(APPEND _defs "-DKEEL_TARGET_SLOT=${KEEL_TARGET_SLOT}"
                          "-DKEEL_TARGET_SLOT_${KEEL_TARGET_SLOT}=1")
    endif()
    set(_incs "-I${CMAKE_SOURCE_DIR}")
    foreach(_dir IN LISTS KEEL_BOARD_LD_INCLUDES)
        list(APPEND _incs "-I${_dir}")
    endforeach()
    add_custom_command(
        OUTPUT "${_out}"
        COMMAND "${CMAKE_C_COMPILER}" -E -P -x c ${_defs} ${_incs}
                -MD -MF "${_dep}" -MT "${_out}" -o "${_out}" "${SRC}"
        DEPFILE "${_dep}"
        DEPENDS "${SRC}" ${KEEL_BOARD_LD_DEPS}
        COMMENT "Preprocessing linker script ${_base}.ld.S"
        VERBATIM
    )
    add_custom_target(keel_ld ALL DEPENDS "${_out}")
    set(${OUT_VAR} "${_out}" PARENT_SCOPE)
endfunction()
# Emit firmware.bin/.hex and a Berkeley size report after every firmware link.
function(keel_firmware_artifacts TARGET_NAME)
    set(_dir "${CMAKE_CURRENT_BINARY_DIR}")
    set_target_properties(${TARGET_NAME} PROPERTIES SUFFIX ".elf")
    add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
        COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:${TARGET_NAME}>" "${_dir}/${TARGET_NAME}.bin"
        COMMAND "${CMAKE_OBJCOPY}" -O ihex "$<TARGET_FILE:${TARGET_NAME}>" "${_dir}/${TARGET_NAME}.hex"
        COMMAND "${CMAKE_SIZE}" --format=berkeley "$<TARGET_FILE:${TARGET_NAME}>"
        COMMENT "Generating ${TARGET_NAME}.bin/.hex and size report"
        VERBATIM
    )
endfunction()
# Optional pyOCD flash target; reads PYOCD_* cache variables set by the board.
function(keel_firmware_add_flash_target TARGET_NAME DEVICE PACK)
    find_program(_pyocd pyocd HINTS "$ENV{HOME}/.local/bin")
    if(NOT _pyocd OR NOT EXISTS "${PACK}")
        return()
    endif()
    set(_args flash --pack "${PACK}" -t "${DEVICE}")
    if(NOT "${PYOCD_PROBE_UID}" STREQUAL "")
        list(APPEND _args -u "${PYOCD_PROBE_UID}")
    endif()
    if(NOT "${PYOCD_FREQ}" STREQUAL "")
        list(APPEND _args -f "${PYOCD_FREQ}")
    endif()
    if(NOT "${KEEL_TARGET_SLOT}" STREQUAL "" AND NOT "${PYOCD_EXTRA_ARGS}" MATCHES "(^| )-e( |$)|--erase")
        list(APPEND _args -e sector)
    endif()
    if(NOT "${PYOCD_EXTRA_ARGS}" STREQUAL "")
        separate_arguments(_extra UNIX_COMMAND "${PYOCD_EXTRA_ARGS}")
        list(APPEND _args ${_extra})
    endif()
    add_custom_target(flash
        COMMAND "${_pyocd}" ${_args} "$<TARGET_FILE:${TARGET_NAME}>"
        DEPENDS ${TARGET_NAME}
        USES_TERMINAL
        COMMENT "Flashing ${TARGET_NAME} to ${DEVICE} via pyOCD"
    )
endfunction()
