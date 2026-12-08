# Magelight UI on Fallout 4: the F4SE plugin. Its own project; the Skyrim host's build is untouched.
cmake_minimum_required(VERSION 3.24)
# Libraries come from vcpkg (vcpkg.json; CommonLibF4RD is the overlay port ports/commonlibf4rd), as the root's do.
if(NOT DEFINED VCPKG_TARGET_TRIPLET)
    set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "")
endif()
project(MagelightF4 VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

find_package(CommonLibF4 CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)

# Magelight.dll, as on Skyrim: api/MagelightUI_API.h finds the host by that name.
add_library(MagelightF4 SHARED src/Plugin.cpp)
set_target_properties(MagelightF4 PROPERTIES OUTPUT_NAME "Magelight" PREFIX "")

target_precompile_headers(MagelightF4 PRIVATE cmake/PCH.h)
target_compile_definitions(MagelightF4 PRIVATE
    PLUGIN_NAME="Magelight"
    PLUGIN_VERSION="${PROJECT_VERSION}"
    PLUGIN_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    PLUGIN_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    PLUGIN_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
target_compile_options(MagelightF4 PRIVATE /W4 /permissive- /utf-8 /EHsc)
target_link_libraries(MagelightF4 PRIVATE CommonLibF4::CommonLibF4 fmt::fmt spdlog::spdlog)
target_link_options(MagelightF4 PRIVATE /OPT:REF /OPT:ICF)
