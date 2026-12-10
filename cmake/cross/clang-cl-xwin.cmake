# Cross-compile for x64 Windows (MSVC ABI) on Linux: clang-cl, lld-link and llvm-rc against an xwin splat.
# MAGELIGHT_XWIN is the splat's folder, the one holding crt/ and sdk/.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

if(NOT DEFINED ENV{MAGELIGHT_XWIN} OR NOT EXISTS "$ENV{MAGELIGHT_XWIN}/crt/include")
    message(FATAL_ERROR "MAGELIGHT_XWIN must name an xwin splat (crt/ and sdk/ inside)")
endif()
set(XWIN "$ENV{MAGELIGHT_XWIN}")

set(CMAKE_C_COMPILER   clang-cl)
set(CMAKE_CXX_COMPILER clang-cl)
set(CMAKE_LINKER       lld-link)
set(CMAKE_RC_COMPILER  llvm-rc)
set(CMAKE_MT           llvm-mt)

set(_xwin_includes crt/include sdk/include/ucrt sdk/include/um sdk/include/shared sdk/include/winrt)
set(_cl_flags "--target=x86_64-pc-windows-msvc")
set(_rc_flags "")
foreach(_dir IN LISTS _xwin_includes)
    string(APPEND _cl_flags " /imsvc${XWIN}/${_dir}")
    string(APPEND _rc_flags " -I${XWIN}/${_dir}")
endforeach()
set(CMAKE_C_FLAGS_INIT   "${_cl_flags}")
set(CMAKE_CXX_FLAGS_INIT "${_cl_flags}")
set(CMAKE_RC_FLAGS_INIT  "${_rc_flags}")

set(_link_flags "/libpath:${XWIN}/crt/lib/x86_64 /libpath:${XWIN}/sdk/lib/um/x86_64 /libpath:${XWIN}/sdk/lib/ucrt/x86_64")
foreach(_type EXE SHARED MODULE)
    set(CMAKE_${_type}_LINKER_FLAGS_INIT "${_link_flags}")
endforeach()

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM BEFORE)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# a splat has release runtime libraries only, and CMake's compiler check links the debug ones
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
