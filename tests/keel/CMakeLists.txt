include(CheckLanguage)
add_library(keel_host_port INTERFACE)
target_sources(keel_host_port INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/host_port.c")
target_link_libraries(keel_host_port INTERFACE keel_core project_warnings keel_host_flags)

keel_add_host_test(keel_core_tests SRCS test_core.c)
if(KEEL_HOST_FREERTOS)
    include("${CMAKE_SOURCE_DIR}/bsp/rtos/freertos/freertos.cmake")
    set(_freertos_posix_dir "${CMAKE_SOURCE_DIR}/third_party/freertos_kernel/portable/ThirdParty/GCC/Posix")
    keel_freertos_add_port(
        SRCS
            "${_freertos_posix_dir}/port.c"
            "${_freertos_posix_dir}/utils/wait_for_event.c"
        INC
            "${_freertos_posix_dir}"
            "${_freertos_posix_dir}/utils"
        LIBS pthread
        POSIX
    )
    target_link_libraries(keel_core_tests PRIVATE keel_rtos)
    keel_add_host_test(keel_rtos_posix_tests FREERTOS SRCS test_rtos_posix.c)
endif()
if(UNIX)
    keel_add_host_test(keel_tsan_tests SRCS test_tsan.c LIBS pthread)
endif()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME check_helper_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/keel/test_check.py
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    )
endif()
check_language(CXX)
if(CMAKE_CXX_COMPILER)
    enable_language(CXX)
    keel_add_host_test(keel_cpp_compat_test TEST_NAME cpp17_header_compat SRCS test_cpp_compat.cpp)
    set_target_properties(keel_cpp_compat_test PROPERTIES
        CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
endif()
