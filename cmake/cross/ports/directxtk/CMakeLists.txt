cmake_minimum_required(VERSION 3.21)
project(DirectXTK LANGUAGES CXX)

find_package(directxmath CONFIG REQUIRED)

# beside a pch.h of its own: the library's includes WRL and WIC, which SimpleMath does not use
configure_file(Src/SimpleMath.cpp "${CMAKE_CURRENT_BINARY_DIR}/simplemath/SimpleMath.cpp" COPYONLY)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/simplemath/pch.h" "#define NOMINMAX\n#include <Windows.h>\n")

add_library(DirectXTK STATIC "${CMAKE_CURRENT_BINARY_DIR}/simplemath/SimpleMath.cpp")
target_compile_features(DirectXTK PUBLIC cxx_std_17)
target_include_directories(DirectXTK
    PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/Inc> $<INSTALL_INTERFACE:include/directxtk>)
target_link_libraries(DirectXTK PUBLIC Microsoft::DirectXMath)

install(TARGETS DirectXTK EXPORT directxtk-targets ARCHIVE DESTINATION lib)
install(EXPORT directxtk-targets NAMESPACE Microsoft:: DESTINATION share/directxtk)
install(FILES Inc/SimpleMath.h Inc/SimpleMath.inl DESTINATION include/directxtk)
install(FILES directxtk-config.cmake DESTINATION share/directxtk)
