# Generates firmware metadata header (fw_meta_gen.h) at configure and build time.

set(FW_META_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(FW_META_SCRIPT "${CMAKE_SOURCE_DIR}/cmake/gen_fw_meta.cmake")
option(KEEL_LIVE_BUILD_TIME "Embed live wall-clock build timestamp (breaks no-op incremental builds)" OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(FW_META_BUILD_TYPE_ARG "Release")
else()
    set(FW_META_BUILD_TYPE_ARG "${CMAKE_BUILD_TYPE}")
endif()

# Run once at configure time so generated/fw_meta_gen.h exists immediately.
execute_process(
    COMMAND "${CMAKE_COMMAND}"
            "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
            "-DOUT_DIR=${FW_META_GEN_DIR}"
            "-DBOARD=${BOARD}"
            "-DBOARD_REV=${BOARD_REV}"
            "-DBUILD_TYPE=${FW_META_BUILD_TYPE_ARG}"
            "-DLIVE_BUILD_TIME=${KEEL_LIVE_BUILD_TIME}"
            -P "${FW_META_SCRIPT}"
)

# Refresh on every build so git hash and dirty flag stay current without breaking incremental builds.
add_custom_target(fw_meta_update ALL
    COMMAND "${CMAKE_COMMAND}"
            "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
            "-DOUT_DIR=${FW_META_GEN_DIR}"
            "-DBOARD=${BOARD}"
            "-DBOARD_REV=${BOARD_REV}"
            "-DBUILD_TYPE=${FW_META_BUILD_TYPE_ARG}"
            "-DLIVE_BUILD_TIME=${KEEL_LIVE_BUILD_TIME}"
            -P "${FW_META_SCRIPT}"
    COMMENT "Checking firmware metadata"
)
