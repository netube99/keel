# Generates firmware metadata header (fw_meta_gen.h) at configure time and on every build.
# Works both in include mode (from CMakeLists.txt) and in script mode (`cmake -P`).
# No wall-clock timestamps; identity fields are deterministic.

if(CMAKE_SCRIPT_MODE_FILE)
    if("${GEN_DIR}" STREQUAL "" OR "${OUT_FILE}" STREQUAL "" OR "${SOURCE_DIR}" STREQUAL "")
        message(FATAL_ERROR "fw_meta.cmake requires GEN_DIR, OUT_FILE and SOURCE_DIR.")
    endif()
    foreach(_field TARGET_NAME BOARD_NAME)
        string(LENGTH "${${_field}}" _len)
        if(_len LESS 1 OR _len GREATER 15 OR NOT "${${_field}}" MATCHES "^[A-Za-z0-9._-]+$")
            message(FATAL_ERROR "Invalid .fw_info ${_field} '${${_field}}'.")
        endif()
    endforeach()
    string(LENGTH "${BUILD_TYPE}" _len)
    if(_len LESS 1 OR _len GREATER 7 OR NOT "${BUILD_TYPE}" MATCHES "^[a-z0-9_]+$")
        message(FATAL_ERROR "Invalid .fw_info build_type '${BUILD_TYPE}'.")
    endif()
    foreach(_field VER_MAJOR VER_MINOR VER_PATCH)
        if(NOT "${${_field}}" MATCHES "^(0|[1-9][0-9]*)$" OR "${${_field}}" GREATER 65535)
            message(FATAL_ERROR "Invalid .fw_info ${_field} '${${_field}}'.")
        endif()
    endforeach()

    find_package(Git QUIET)
    set(_git_hash "nogit")
    set(_git_dirty 1)
    if(GIT_FOUND)
        set(_repo_ok 0)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" rev-parse --show-toplevel
            WORKING_DIRECTORY "${SOURCE_DIR}"
            RESULT_VARIABLE _res
            OUTPUT_VARIABLE _top
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        if(_res EQUAL 0 AND NOT "${_top}" STREQUAL "")
            file(REAL_PATH "${SOURCE_DIR}" _real_src)
            file(REAL_PATH "${_top}" _real_top)
            if(_real_top STREQUAL _real_src)
                set(_repo_ok 1)
            endif()
        endif()
        if(_repo_ok)
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" rev-parse --verify HEAD
                WORKING_DIRECTORY "${SOURCE_DIR}"
                RESULT_VARIABLE _res
                OUTPUT_VARIABLE _head
                ERROR_QUIET
                OUTPUT_STRIP_TRAILING_WHITESPACE
            )
            string(LENGTH "${_head}" _head_len)
            if(_res EQUAL 0 AND _head MATCHES "^[0-9a-fA-F]+$"
               AND (_head_len EQUAL 40 OR _head_len EQUAL 64))
                string(TOLOWER "${_head}" _full_hash)
                string(SUBSTRING "${_full_hash}" 0 8 _git_hash)
                set(_git_dirty 0)
                # Root changes, non-ignored untracked files and dirty/mismatched
                # initialized submodules; no-git/unreadable HEAD stays nogit+dirty.
                execute_process(
                    COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=normal
                            --ignore-submodules=none
                    WORKING_DIRECTORY "${SOURCE_DIR}"
                    RESULT_VARIABLE _res
                    OUTPUT_VARIABLE _status
                    ERROR_QUIET
                    OUTPUT_STRIP_TRAILING_WHITESPACE
                )
                if(NOT _res EQUAL 0 OR NOT "${_status}" STREQUAL "")
                    set(_git_dirty 1)
                endif()
            endif()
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
    if("${CMAKE_BUILD_TYPE}" STREQUAL "")
        set(_fw_build_type "default")
    elseif("${CMAKE_BUILD_TYPE}" STREQUAL "Debug")
        set(_fw_build_type "debug")
    elseif("${CMAKE_BUILD_TYPE}" STREQUAL "Release")
        set(_fw_build_type "release")
    elseif("${CMAKE_BUILD_TYPE}" STREQUAL "MinSizeRel")
        set(_fw_build_type "minsize")
    elseif("${CMAKE_BUILD_TYPE}" STREQUAL "RelWithDebInfo")
        set(_fw_build_type "relwith")
    else()
        string(TOLOWER "${CMAKE_BUILD_TYPE}" _fw_build_type)
        string(LENGTH "${_fw_build_type}" _len)
        if(_len LESS 1 OR _len GREATER 7 OR NOT _fw_build_type MATCHES "^[a-z0-9_]+$")
            message(FATAL_ERROR
                "Invalid CMAKE_BUILD_TYPE='${CMAKE_BUILD_TYPE}': expected standard CMake type "
                "or 1-7 chars (case-insensitive, stored lowercase as [a-z0-9_]; no silent truncation).")
        endif()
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
            message(FATAL_ERROR "KEEL_TARGET_VERSION components must be <= 65535.")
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
    string(REPLACE ";" "\\;" _fw_gen_dir_esc "${FW_META_GEN_DIR}")
    string(REPLACE ";" "\\;" _fw_out_file_esc "${FW_META_GEN_DIR}/fw_meta_gen.h")
    string(REPLACE ";" "\\;" _fw_source_dir_esc "${CMAKE_SOURCE_DIR}")
    set(_fw_meta_args
        "-DGEN_DIR=${_fw_gen_dir_esc}"
        "-DOUT_FILE=${_fw_out_file_esc}"
        "-DSOURCE_DIR=${_fw_source_dir_esc}"
        "-DTARGET_NAME=${_fw_target}"
        "-DBOARD_NAME=${_fw_board}"
        "-DVER_MAJOR=${_fw_ver_major}"
        "-DVER_MINOR=${_fw_ver_minor}"
        "-DVER_PATCH=${_fw_ver_patch}"
        "-DBUILD_TYPE=${_fw_build_type}"
    )
    execute_process(
        COMMAND "${CMAKE_COMMAND}" ${_fw_meta_args} -P "${CMAKE_CURRENT_LIST_FILE}"
        RESULT_VARIABLE _meta_res
    )
    if(NOT _meta_res EQUAL 0)
        message(FATAL_ERROR "Failed to generate firmware metadata header (${_meta_res}).")
    endif()
    add_custom_target(fw_meta_update ALL
        COMMAND "${CMAKE_COMMAND}" ${_fw_meta_args} -P "${CMAKE_CURRENT_LIST_FILE}"
        BYPRODUCTS "${FW_META_GEN_DIR}/fw_meta_gen.h"
        COMMENT "Updating firmware metadata header"
        VERBATIM
    )
endif()
