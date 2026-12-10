# x64-windows-static, cross-built on Linux with clang-cl against an xwin splat (CMakePresets.json: linux-clang-cl)
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE static)
set(VCPKG_LIBRARY_LINKAGE static)
# an xwin splat carries no debug CRT
set(VCPKG_BUILD_TYPE release)
# vcpkg applies VCPKG_CRT_LINKAGE only in its own Windows toolchain, which a chainloaded one replaces
set(VCPKG_CMAKE_CONFIGURE_OPTIONS "-DCMAKE_POLICY_DEFAULT_CMP0091=NEW" "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded")
set(VCPKG_ENV_PASSTHROUGH MAGELIGHT_XWIN)
set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/../clang-cl-xwin.cmake")
