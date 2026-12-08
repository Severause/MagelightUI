# Overlay port for CommonLibF4RD (MIT), the F4SE library of the Fallout 4 host (fallout4/). One build serves
# 1.10.163, 1.10.984 and 1.11.x; players need its Runtime Database, Data/F4SE/Plugins/f4rd-runtime.bin.

vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO Zzyxz/CommonLibF4RD
    REF b092bcc70f690b2c51b980c0b251fa56bf2d3460
    SHA512 e08b6a99cbc3a6ed373ca6035293fac50b964ea155cfa101ce84944cd2f6a552060514f6dc97f8ba31009086539476230fe1ca4548203cbb0a7cebf953cd8f52
    HEAD_REF main
    PATCHES
        # MSVC accepts both; clang-cl does not
        0001-BSTPointerAndFlags-move-assign-member-typo.patch
        0002-API-calling-convention-in-function-type.patch
)

# a case-sensitive file system has version.lib only
vcpkg_replace_string("${SOURCE_PATH}/CommonLibF4/CMakeLists.txt" "Version.lib" "version.lib")

vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}/CommonLibF4")
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME CommonLibF4 CONFIG_PATH lib/cmake/CommonLibF4)
vcpkg_copy_pdbs()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
