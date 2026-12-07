# Cross-compile 32-bit Windows (MSVC ABI) on macOS with LLVM and an xwin splat.
# Uses the project's own toolchain in .toolchain/ (tools/setup-toolchain.sh) when it is there, otherwise Homebrew's
# LLVM and ~/.xwin. On Windows, configure without this file and use Visual Studio (x86 / Win32).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR X86)

get_filename_component(_tc "${CMAKE_CURRENT_LIST_DIR}/../.toolchain" ABSOLUTE)
if(EXISTS "${_tc}/llvm/bin/clang-cl")
  set(LLVM_BIN ${_tc}/llvm/bin)
  set(CMAKE_LINKER ${LLVM_BIN}/lld-link)
else()
  set(LLVM_BIN /opt/homebrew/opt/llvm/bin)
  set(CMAKE_LINKER /opt/homebrew/opt/lld/bin/lld-link)
endif()
# Also replaces a cached ninja that is gone (a build tree configured with Homebrew's).
if(EXISTS "${_tc}/bin/ninja" AND NOT EXISTS "${CMAKE_MAKE_PROGRAM}")
  set(CMAKE_MAKE_PROGRAM ${_tc}/bin/ninja CACHE FILEPATH "" FORCE)
endif()
set(CMAKE_C_COMPILER ${LLVM_BIN}/clang-cl)
set(CMAKE_CXX_COMPILER ${LLVM_BIN}/clang-cl)
set(CMAKE_RC_COMPILER ${LLVM_BIN}/llvm-rc)
set(CMAKE_MT ${LLVM_BIN}/llvm-mt)

if(EXISTS "${_tc}/xwin/crt")
  set(XWIN ${_tc}/xwin)
else()
  set(XWIN $ENV{HOME}/.xwin)
endif()
set(_inc "/imsvc${XWIN}/crt/include /imsvc${XWIN}/sdk/include/ucrt /imsvc${XWIN}/sdk/include/um /imsvc${XWIN}/sdk/include/shared /imsvc${XWIN}/sdk/include/winrt")
set(CMAKE_C_FLAGS_INIT "--target=i686-pc-windows-msvc ${_inc}")
set(CMAKE_CXX_FLAGS_INIT "--target=i686-pc-windows-msvc ${_inc}")
set(CMAKE_RC_FLAGS_INIT "/I ${XWIN}/crt/include /I ${XWIN}/sdk/include/ucrt /I ${XWIN}/sdk/include/um /I ${XWIN}/sdk/include/shared")
set(_lib "/libpath:${XWIN}/crt/lib/x86 /libpath:${XWIN}/sdk/lib/um/x86 /libpath:${XWIN}/sdk/lib/ucrt/x86")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_lib}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_lib}")

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
# pkg-config describes the build host's libraries (macOS, Homebrew), never the Windows target's: none are found.
set(ENV{PKG_CONFIG_LIBDIR} "${CMAKE_CURRENT_LIST_DIR}/no-pkgconfig")
set(ENV{PKG_CONFIG_PATH} "")
