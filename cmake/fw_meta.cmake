# Generates firmware metadata header (fw_meta_gen.h) at configure time and on every build.
# Works both in include mode (from CMakeLists.txt) and in script mode (`cmake -P`).
# Defaults avoid wall-clock timestamps so builds stay reproducible.
if(CMAKE_SCRIPT_MODE_FILE)
    find_package(Git QUIET)
    set(_git_hash "nogit")
    set(_git_dirty 0)
    if(GIT_FOUND AND EXISTS "${SOURCE_DIR}/.git")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" rev-parse --short=8 HEAD
            WORKING_DIRECTORY "${SOURCE_DIR}"
            RESULT_VARIABLE _res
            OUTPUT_VARIABLE _out
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        if(_res EQUAL 0 AND NOT "${_out}" STREQUAL "")
            set(_git_hash "${_out}")
        endif()
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=no
            WORKING_DIRECTORY "${SOURCE_DIR}"
            RESULT_VARIABLE _res
            OUTPUT_VARIABLE _out
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        if(_res EQUAL 0 AND NOT "${_out}" STREQUAL "")
            set(_git_dirty 1)
        endif()
    endif()
    file(MAKE_DIRECTORY "${GEN_DIR}")
    file(CONFIGURE
        OUTPUT "${OUT_FILE}"
        CONTENT
"#ifndef FW_META_GEN_H
#define FW_META_GEN_H
#define FW_META_TARGET     \"${TARGET_NAME}\"
#define FW_META_BOARD      \"${BOARD_NAME}\"
#define FW_META_VER_MAJOR  ${VER_MAJOR}u
#define FW_META_VER_MINOR  ${VER_MINOR}u
#define FW_META_VER_PATCH  ${VER_PATCH}u
#define FW_META_GIT_HASH   \"${_git_hash}\"
#define FW_META_GIT_DIRTY  ${_git_dirty}u
#define FW_META_BUILD_TYPE \"${BUILD_TYPE}\"
#endif /* FW_META_GEN_H */
"
    )
else()
    set(FW_META_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
    # Short, deterministic build-type token (fits build_type[8] in keel_fw_info_t).
    if(NOT CMAKE_BUILD_TYPE)
        set(_fw_build_type "default")
    elseif(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(_fw_build_type "debug")
    elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
        set(_fw_build_type "release")
    elseif(CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
        set(_fw_build_type "minsize")
    elseif(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
        set(_fw_build_type "relwith")
    else()
        string(TOLOWER "${CMAKE_BUILD_TYPE}" _fw_build_type)
        string(SUBSTRING "${_fw_build_type}" 0 7 _fw_build_type)
    endif()
    set(_fw_ver_major "0")
    set(_fw_ver_minor "0")
    set(_fw_ver_patch "0")
    if(DEFINED KEEL_TARGET_VERSION AND NOT "${KEEL_TARGET_VERSION}" STREQUAL "")
        if(NOT KEEL_TARGET_VERSION MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
            message(FATAL_ERROR "Invalid KEEL_TARGET_VERSION='${KEEL_TARGET_VERSION}'. Expected MAJOR.MINOR.PATCH without leading zeros.")
        endif()
        set(_fw_ver_major "${CMAKE_MATCH_1}")
        set(_fw_ver_minor "${CMAKE_MATCH_2}")
        set(_fw_ver_patch "${CMAKE_MATCH_3}")
        if(_fw_ver_major GREATER 65535 OR _fw_ver_minor GREATER 65535 OR _fw_ver_patch GREATER 65535)
            message(FATAL_ERROR "KEEL_TARGET_VERSION components must be <= 65535 (uint16_t .fw_info fields).")
        endif()
    elseif(NOT "${KEEL_BOARD}" STREQUAL "")
        message(FATAL_ERROR "KEEL_TARGET_VERSION is required in targets/${KEEL_TARGET}/target.cmake (MAJOR.MINOR.PATCH).")
    endif()
    set(_fw_target "host")
    if(NOT "${KEEL_TARGET}" STREQUAL "")
        set(_fw_target "${KEEL_TARGET}")
    endif()
    set(_fw_board "host")
    if(DEFINED KEEL_BOARD_TAG AND NOT "${KEEL_BOARD_TAG}" STREQUAL "")
        set(_fw_board "${KEEL_BOARD_TAG}")
    elseif(NOT "${KEEL_BOARD}" STREQUAL "")
        set(_fw_board "${KEEL_BOARD}")
    endif()
    set(_fw_meta_args
        "-DGEN_DIR=${FW_META_GEN_DIR}"
        "-DOUT_FILE=${FW_META_GEN_DIR}/fw_meta_gen.h"
        "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "-DTARGET_NAME=${_fw_target}"
        "-DBOARD_NAME=${_fw_board}"
        "-DVER_MAJOR=${_fw_ver_major}"
        "-DVER_MINOR=${_fw_ver_minor}"
        "-DVER_PATCH=${_fw_ver_patch}"
        "-DBUILD_TYPE=${_fw_build_type}"
    )
    execute_process(COMMAND "${CMAKE_COMMAND}" ${_fw_meta_args} -P "${CMAKE_CURRENT_LIST_FILE}")
    add_custom_target(fw_meta_update ALL
        COMMAND "${CMAKE_COMMAND}" ${_fw_meta_args} -P "${CMAKE_CURRENT_LIST_FILE}"
        BYPRODUCTS "${FW_META_GEN_DIR}/fw_meta_gen.h"
        COMMENT "Updating firmware metadata header"
        VERBATIM
    )
endif()
