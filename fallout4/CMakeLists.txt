# Magelight UI on Fallout 4: the F4SE plugin. Its own project; the Skyrim host's build is untouched.
# The host is the Skyrim host's (../src), with this game's side of the game layer from src/ (Game.h).
cmake_minimum_required(VERSION 3.24)
# Libraries come from vcpkg (vcpkg.json; CommonLibF4RD is the overlay port ports/commonlibf4rd), as the root's do.
if(NOT DEFINED VCPKG_TARGET_TRIPLET)
    set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "")
endif()
# The host's version is the root project's: manifests' minHost is checked against it.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt" _host_version REGEX "^    VERSION [0-9]+\\.[0-9]+\\.[0-9]+$")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" _host_version "${_host_version}")
if(NOT _host_version)
    message(FATAL_ERROR "The host version was not found in ../CMakeLists.txt")
endif()
project(MagelightF4 VERSION ${_host_version} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()

find_package(CommonLibF4 CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(minhook CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)

set(HOST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src")
set(ULTRALIGHT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../extern/ultralight")
if(NOT EXISTS "${ULTRALIGHT_DIR}/include/Ultralight/Ultralight.h")
    message(FATAL_ERROR "Ultralight SDK not found at ${ULTRALIGHT_DIR} (extern/README.md).")
endif()

set(PLUGIN_NAME "Magelight")
set(PLUGIN_AUTHOR "Severause")
set(PLUGIN_VERSION "${PROJECT_VERSION}")
set(RC_DESCRIPTION "${PLUGIN_NAME} F4SE Plugin")
set(_f4_project_name "${PROJECT_NAME}")
set(PROJECT_NAME "${PLUGIN_NAME}")
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/version.rc @ONLY)
set(RC_DESCRIPTION "Magelight UI GPU driver (Zlib, Ultralight SDK reference driver-derived)")
set(PROJECT_NAME "MagelightGPU")
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/version_gpu.rc @ONLY)
set(PROJECT_NAME "${_f4_project_name}")

# Magelight.dll, as on Skyrim: api/MagelightUI_API.h finds the host by that name.
add_library(MagelightF4 SHARED
    src/Plugin.cpp
    src/Game.cpp
    src/NoVR.cpp
    src/Papyrus.cpp
    ${HOST_DIR}/Magelight.cpp
    ${HOST_DIR}/MagelightApiExport.cpp
    ${HOST_DIR}/MagelightApi4.cpp
    ${HOST_DIR}/MagelightManifest.cpp
    ${HOST_DIR}/MagelightLauncher.cpp
    ${HOST_DIR}/MagelightPapyrus.cpp
    ${HOST_DIR}/MagelightSound.cpp
    ${HOST_DIR}/MagelightDevWatch.cpp
    ${HOST_DIR}/MagelightFonts.cpp
    ${HOST_DIR}/MagelightSysInfo.cpp
    ${HOST_DIR}/MagelightLog.cpp
    ${HOST_DIR}/MagelightFonts.rc
    ${CMAKE_CURRENT_BINARY_DIR}/version.rc
)
set_source_files_properties(${HOST_DIR}/MagelightFonts.rc PROPERTIES OBJECT_DEPENDS ${HOST_DIR}/fonts/DejaVuSans.ttf)
set_target_properties(MagelightF4 PROPERTIES OUTPUT_NAME "${PLUGIN_NAME}" PREFIX "")

target_include_directories(MagelightF4 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${HOST_DIR})
target_include_directories(MagelightF4 SYSTEM PRIVATE ${ULTRALIGHT_DIR}/include)
target_precompile_headers(MagelightF4 PRIVATE cmake/PCH.h)
set_source_files_properties(${HOST_DIR}/MagelightFonts.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)

# The SDK's Windows font loader, compiled in place and unmodified, as the root does (invariant 4).
set(ULTRALIGHT_PLATFORM_DIR "${ULTRALIGHT_DIR}/platform")
set(MAGELIGHT_PLATFORM_SOURCES
    ${ULTRALIGHT_PLATFORM_DIR}/src/fonts/FontLoaderWin.cpp
    ${ULTRALIGHT_PLATFORM_DIR}/src/fonts/TextAnalysisSource.cpp
)
target_sources(MagelightF4 PRIVATE ${MAGELIGHT_PLATFORM_SOURCES})
target_include_directories(MagelightF4 SYSTEM PRIVATE ${ULTRALIGHT_PLATFORM_DIR}/include)
set_source_files_properties(${MAGELIGHT_PLATFORM_SOURCES} PROPERTIES SKIP_PRECOMPILE_HEADERS ON COMPILE_OPTIONS "/wd5043")
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set_property(SOURCE ${MAGELIGHT_PLATFORM_SOURCES} APPEND PROPERTY COMPILE_OPTIONS "/Zc:twoPhase-")
endif()

target_link_directories(MagelightF4 PRIVATE ${ULTRALIGHT_DIR}/lib)
target_link_libraries(MagelightF4 PRIVATE
    CommonLibF4::CommonLibF4
    fmt::fmt
    spdlog::spdlog
    minhook::minhook
    nlohmann_json::nlohmann_json
    Ultralight
    UltralightCore
    WebCore
    dwrite
    d3d11
    d3dcompiler
    windowscodecs
    imm32
    ole32
    xinput9_1_0     # the pad's state for the gamepad layer (src/Game.cpp)
    delayimp
)
# The Ultralight runtime is loaded by full path from F4SE/Plugins/Magelight (invariant 3).
target_link_options(MagelightF4 PRIVATE
    "/DELAYLOAD:Ultralight.dll"
    "/DELAYLOAD:UltralightCore.dll"
    "/DELAYLOAD:WebCore.dll"
    /OPT:REF
    /OPT:ICF
)
target_compile_definitions(MagelightF4 PRIVATE
    PLUGIN_NAME="${PLUGIN_NAME}"
    PLUGIN_AUTHOR="${PLUGIN_AUTHOR}"
    PLUGIN_VERSION="${PLUGIN_VERSION}"
    PLUGIN_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    PLUGIN_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    PLUGIN_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
target_compile_options(MagelightF4 PRIVATE /W4 /permissive- /utf-8 /EHsc)

# MagelightGPU.dll: the root's GPU driver, built here too so this project stages on its own.
set(ULTRALIGHT_SHADER_HEADERS "${ULTRALIGHT_DIR}/platform/shaders/generated/headers")
add_library(MagelightGPU SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/../gpu/MagelightGpuDriver.cpp
    ${ULTRALIGHT_DIR}/platform/src/gpu/async/GPUDriverAsync.cpp
    ${ULTRALIGHT_DIR}/platform/src/gpu/async/GPUAllocator.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/version_gpu.rc
)
target_include_directories(MagelightGPU PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../gpu)
target_include_directories(MagelightGPU SYSTEM PRIVATE ${ULTRALIGHT_DIR}/include ${ULTRALIGHT_SHADER_HEADERS}
                           ${ULTRALIGHT_DIR}/platform/include)
target_link_directories(MagelightGPU PRIVATE ${ULTRALIGHT_DIR}/lib)
target_link_libraries(MagelightGPU PRIVATE Ultralight UltralightCore d3d11)
target_compile_definitions(MagelightGPU PRIVATE MGGPU_BUILD NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(MagelightGPU PRIVATE /permissive- /utf-8)
set_target_properties(MagelightGPU PROPERTIES OUTPUT_NAME "MagelightGPU" PREFIX "")
