cmake_minimum_required(VERSION 3.21)

# Set vcpkg triplet before project() if not already set (mirrors SeverActionsNative)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE AND DEFINED ENV{VCPKG_ROOT})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "")
endif()
if(NOT DEFINED VCPKG_TARGET_TRIPLET)
    set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "")
endif()

project(
    Magelight
    VERSION 1.11.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()

# CommonLibSSE-NG from the pinned overlay port (ports/commonlibsse-ng). Its
# exported target re-exports DirectXTK / DirectXMath / fmt / spdlog as interface
# dependencies, so each must be findable here; rapidcsv rides in vcpkg.json for
# the port's internal sources. Built without xbyak (SKSE_SUPPORT_XBYAK off):
# Magelight's only trampoline use, write_call, does not need it.
find_package(directxtk CONFIG REQUIRED)
find_package(directxmath CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(minhook CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(CommonLibSSE CONFIG REQUIRED)

# A case-sensitive file system has the Windows SDK's import libraries under lowercase names.
get_target_property(_clib_links CommonLibSSE::CommonLibSSE INTERFACE_LINK_LIBRARIES)
set(_clib_links_lower "")
foreach(_lib IN LISTS _clib_links)
    if(_lib MATCHES "^[A-Za-z0-9]+\\.lib$")
        string(TOLOWER "${_lib}" _lib)
    endif()
    list(APPEND _clib_links_lower "${_lib}")
endforeach()
set_target_properties(CommonLibSSE::CommonLibSSE PROPERTIES INTERFACE_LINK_LIBRARIES "${_clib_links_lower}")

set(PLUGIN_NAME "${PROJECT_NAME}")
set(PLUGIN_AUTHOR "Severause")
set(PLUGIN_VERSION "${PROJECT_VERSION}")

set(RC_DESCRIPTION "${PLUGIN_NAME} SKSE Plugin")
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/version.rc.in
    ${CMAKE_CURRENT_BINARY_DIR}/version.rc
    @ONLY
)
# The GPU driver carries its own resource (same single version source): the
# packaging lint checks MagelightGPU.dll's FileVersion against CMake's VERSION.
set(RC_DESCRIPTION "Magelight UI GPU driver (Zlib, Ultralight SDK reference driver-derived)")
set(_host_project_name "${PROJECT_NAME}")
set(PROJECT_NAME "MagelightGPU")
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/version.rc.in
    ${CMAKE_CURRENT_BINARY_DIR}/version_gpu.rc
    @ONLY
)
set(PROJECT_NAME "${_host_project_name}")

# Vendored Ultralight SDK (extern/ultralight — fetched by setup, see build.ps1).
set(ULTRALIGHT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/ultralight")
if(NOT EXISTS "${ULTRALIGHT_DIR}/include/Ultralight/Ultralight.h")
    message(FATAL_ERROR "Ultralight SDK not found at ${ULTRALIGHT_DIR} — fetch it per extern/README.md, then run build.ps1.")
endif()

add_library(${PROJECT_NAME} SHARED
    src/main.cpp
    src/Magelight.cpp
    src/MagelightApiExport.cpp
    src/MagelightApi4.cpp
    src/MagelightManifest.cpp
    src/MagelightLauncher.cpp
    src/MagelightSound.cpp       # host-played UI sounds
    src/MagelightDevWatch.cpp
    src/MagelightPapyrus.cpp
    # Skyrim VR presenter (docs/VR_PRESENTER.md; shared state in src/MagelightVR/State.h);
    # runtime-gated, no openvr link
    src/MagelightVR/Runtime.cpp
    src/MagelightVR/Overlays.cpp
    src/MagelightVR/Laser.cpp
    src/MagelightVR/Input.cpp
    src/MagelightVR/Bindings.cpp
    src/MagelightVR/Lifecycle.cpp
    src/MagelightFonts.cpp       # the font loader whose last resort always loads
    src/MagelightSysInfo.cpp     # game, Windows, CPU and GPU lines at the top of the log
    src/MagelightLog.cpp
    src/skyrim/Game.cpp          # the game under the host (src/Game.h)
    src/skyrim/Controls.cpp
    src/skyrim/Papyrus.cpp       # the Papyrus tier's registration and events (src/MagelightPapyrus.cpp has the natives)
    src/MagelightFonts.rc        # the bundled fallback font (src/fonts/DejaVuSans.ttf)
    ${CMAKE_CURRENT_BINARY_DIR}/version.rc
)

# rc's dependency scan sees #include only, not an RCDATA file: name the font, or a swap never relinks.
set_source_files_properties(src/MagelightFonts.rc PROPERTIES
    OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/fonts/DejaVuSans.ttf)

# src/skyrim: this game's side of the game layer (Engine.h; Game.cpp implements src/Game.h)
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/src/skyrim)
# SYSTEM: the SDK's headers are third-party code (/external:W0). Their unreferenced-parameter
# warnings (over a hundred per build) otherwise bury the host's own.
target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE ${ULTRALIGHT_DIR}/include)

# CommonLib, precompiled once for every host TU (it is most of each TU's parse time). Not for
# MagelightFonts.cpp: tools/font-test compiles it with no CommonLib, so it must not come to rely on one.
target_precompile_headers(${PROJECT_NAME} PRIVATE cmake/PCH.h)
set_source_files_properties(src/MagelightFonts.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)

# The SDK's Windows font loader (Zlib, extern/ultralight/platform/LICENSE), compiled in place and unmodified so that
# AppCore.dll is not shipped: 2.0's AppCore imports CoreMessaging.dll and the WinRT api-sets, which no other runtime
# DLL needs. These two files only: Factories.cpp would pull in the platform's file system (BSD), clipboard, logger
# and GPU contexts. Never copy platform files into this repository (platform/shaders/generated is proprietary).
set(ULTRALIGHT_PLATFORM_DIR "${ULTRALIGHT_DIR}/platform")
set(MAGELIGHT_PLATFORM_SOURCES
    ${ULTRALIGHT_PLATFORM_DIR}/src/fonts/FontLoaderWin.cpp
    ${ULTRALIGHT_PLATFORM_DIR}/src/fonts/TextAnalysisSource.cpp
)
foreach(_f ${MAGELIGHT_PLATFORM_SOURCES})
    if(NOT EXISTS "${_f}")
        message(FATAL_ERROR "Ultralight platform source not found: ${_f} (Ultralight 2.0 SDK layout).")
    endif()
endforeach()
target_sources(${PROJECT_NAME} PRIVATE ${MAGELIGHT_PLATFORM_SOURCES})
target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE ${ULTRALIGHT_PLATFORM_DIR}/include)
# C5043: TextAnalysisSource.cpp's definitions omit the throw() its header declares (the SDK's code, harmless).
set_source_files_properties(${MAGELIGHT_PLATFORM_SOURCES} PROPERTIES
    SKIP_PRECOMPILE_HEADERS ON
    COMPILE_OPTIONS "/wd5043"
)
# clang-cl: wrl.h, which the font loader includes, parses only with MSVC's delayed template parsing.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set_property(SOURCE ${MAGELIGHT_PLATFORM_SOURCES} APPEND PROPERTY COMPILE_OPTIONS "/Zc:twoPhase-")
endif()

target_link_directories(${PROJECT_NAME} PRIVATE ${ULTRALIGHT_DIR}/lib)

target_link_libraries(${PROJECT_NAME} PRIVATE
    CommonLibSSE::CommonLibSSE
    minhook::minhook
    nlohmann_json::nlohmann_json
    Ultralight
    UltralightCore
    WebCore
    dwrite          # the platform font loader and MagelightFonts
    d3d11
    d3dcompiler
    windowscodecs   # cursor art (WIC PNG decode)
    imm32           # IME composition (0.27.0)
    ole32
    delayimp
)

# The Ultralight runtime DLLs live in Data/SKSE/Plugins/Magelight/, NOT next to
# the game exe — the loader would fail our import table at plugin-load time.
# Delay-load all three; Magelight::PreloadRuntime() LoadLibrary's them from the
# right directory before any Ultralight symbol is touched, and the delay-load
# thunks then resolve against the already-loaded modules.
target_link_options(${PROJECT_NAME} PRIVATE
    "/DELAYLOAD:Ultralight.dll"
    "/DELAYLOAD:UltralightCore.dll"
    "/DELAYLOAD:WebCore.dll"
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    PLUGIN_NAME="${PLUGIN_NAME}"
    PLUGIN_AUTHOR="${PLUGIN_AUTHOR}"
    PLUGIN_VERSION="${PLUGIN_VERSION}"
    # SKSE declaration version derives from CMake — the single-source rule
    # SeverActionsNative adopted after its declaration sat at 3.0.7.0 for ~30
    # releases. Bake the lesson in from day one.
    PLUGIN_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    PLUGIN_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    PLUGIN_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    # /we4211: a `static` redefinition of a name declared extern is an error, not a
    # warning that quietly gives that translation unit its own copy.
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /permissive- /utf-8 /Zc:preprocessor /we4211)
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
    OUTPUT_NAME "${PLUGIN_NAME}"
    PREFIX ""
    # Static CRT to match CommonLibSSE's x64-windows-static build (the LNK2038
    # RuntimeLibrary mismatch otherwise). The Ultralight .libs are IMPORT libs
    # (pure thunks, CRT-agnostic), so /MT is safe alongside them.
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)

# ── MagelightGPU.dll — the GPU backend (see gpu/README.md) ───────────────────
# Adapted from the Ultralight 2.0 SDK's reference D3D11 GPUDriver (platform/src,
# Zlib licence). It stays its OWN dynamically-loaded DLL: the host talks to it
# only through the C ABI in gpu/MagelightGpuApi.h and falls back to the CPU
# surface path when it is absent. No CommonLib dependency. No /DELAYLOAD: the
# host loads it AFTER preloading the (namespaced) runtime, and the stage step
# patches this DLL's Ultralight import names like every other binary.
# The compiled shaders come from the SDK's generated d3d11 headers through the
# include path below; they are proprietary to Ultralight (licensed only for use
# with Ultralight), so they are never copied into this repository.
set(ULTRALIGHT_SHADER_HEADERS "${ULTRALIGHT_DIR}/platform/shaders/generated/headers")
if(NOT EXISTS "${ULTRALIGHT_SHADER_HEADERS}/d3d11/shaders.h")
    message(FATAL_ERROR "Ultralight D3D11 shader headers not found at ${ULTRALIGHT_SHADER_HEADERS}/d3d11 (Ultralight 2.0 SDK layout).")
endif()
# The async path's recorder is the SDK's own (zlib), built in place like the font loader: never copied here.
set(ULTRALIGHT_ASYNC_SOURCES
    ${ULTRALIGHT_DIR}/platform/src/gpu/async/GPUDriverAsync.cpp
    ${ULTRALIGHT_DIR}/platform/src/gpu/async/GPUAllocator.cpp
)
foreach(_mgl_async ${ULTRALIGHT_ASYNC_SOURCES})
    if(NOT EXISTS "${_mgl_async}")
        message(FATAL_ERROR "Ultralight async GPU driver source not found: ${_mgl_async} (2.0.0-beta.3 or later).")
    endif()
endforeach()
add_library(MagelightGPU SHARED gpu/MagelightGpuDriver.cpp ${ULTRALIGHT_ASYNC_SOURCES} ${CMAKE_CURRENT_BINARY_DIR}/version_gpu.rc)
target_include_directories(MagelightGPU PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gpu)
target_include_directories(MagelightGPU SYSTEM PRIVATE ${ULTRALIGHT_DIR}/include ${ULTRALIGHT_SHADER_HEADERS}
                           ${ULTRALIGHT_DIR}/platform/include)
target_link_directories(MagelightGPU PRIVATE ${ULTRALIGHT_DIR}/lib)
target_link_libraries(MagelightGPU PRIVATE Ultralight UltralightCore d3d11)
target_compile_definitions(MagelightGPU PRIVATE MGGPU_BUILD NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
    target_compile_options(MagelightGPU PRIVATE /permissive- /utf-8)
    # /W4 for our own file alone: the SDK's sources are not written for it.
    set_source_files_properties(gpu/MagelightGpuDriver.cpp PROPERTIES COMPILE_OPTIONS "/W4")
endif()
set_target_properties(MagelightGPU PROPERTIES
    OUTPUT_NAME "MagelightGPU"
    PREFIX ""
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)

# Release keeps full PDBs for both DLLs — the crash telemetry's offsets are
# only decodable against the shipped build's symbols. package.ps1 emits
# them as a separate symbols zip; players never see them. Before 0.28.6 Release
# builds had no PDBs at all. (/OPT:REF+ICF are re-stated because /DEBUG alone
# would turn them off.)
foreach(_mgl_target ${PROJECT_NAME} MagelightGPU)
    target_compile_options(${_mgl_target} PRIVATE $<$<CONFIG:Release>:/Zi>)
    target_link_options(${_mgl_target} PRIVATE
        $<$<CONFIG:Release>:/DEBUG>
        $<$<CONFIG:Release>:/OPT:REF>
        $<$<CONFIG:Release>:/OPT:ICF>
    )
endforeach()

# In-game test plugins (tools/*/ingame): off by default, never staged or packaged.
option(MG_TEST_PLUGINS "Build the in-game test plugins under tools/*/ingame" OFF)
if(MG_TEST_PLUGINS)
    add_subdirectory(tools/pageroot-test/ingame)
    add_subdirectory(tools/a11y-test/ingame)
endif()
