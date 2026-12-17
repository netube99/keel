add_subdirectory(keel)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/product/CMakeLists.txt")
    add_subdirectory(product)
endif()
