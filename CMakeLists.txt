cmake_minimum_required(VERSION 3.20)
project(ReContractsMod LANGUAGES C CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "HitmanContracts.exe is 32-bit: build for x86 (Win32).")
endif()

# SDL3 (zlib licence) for the modern paths: gamepads, the window, the GPU renderer. Built from source, static, with the
# same static CRT as the DLL, so nothing new has to sit next to the game.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz
  URL_HASH SHA256=9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
# (Windows HIDAPI needs no libusb; a build host's own libusb - Homebrew on CI - must not be picked up)
set(SDL_HIDAPI_LIBUSB OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SDL3)

# Audio=OpenAL (src/modern/audio.cpp): DSOAL (DirectSound on OpenAL, LGPL 2.1) and OpenAL Soft (LGPL 2, its EAX
# emulation on EFX) as separate DLLs beside the game - build/dsoal.dll and build/dsoal-aldrv.dll with their licences -
# built from pinned sources with this toolchain and a static CRT.
option(RECONTRACTS_AUDIO "Build DSOAL and OpenAL Soft for Audio=OpenAL" ON)
if(RECONTRACTS_AUDIO)
  include(ExternalProject)
  set(AUDIO_ARGS -DCMAKE_BUILD_TYPE=Release -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded)
  if(CMAKE_TOOLCHAIN_FILE)
    list(APPEND AUDIO_ARGS -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE})
  endif()
  ExternalProject_Add(openal_soft
    URL https://github.com/kcat/openal-soft/archive/refs/tags/1.25.2.tar.gz
    URL_HASH SHA256=fb27e5839aa11f0e5b9d33756965291fad5d6909ab928ea1f796f4a1a6877894
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    PATCH_COMMAND ${CMAKE_COMMAND} -DFILE=<SOURCE_DIR>/common/opthelpers.h -P ${CMAKE_SOURCE_DIR}/cmake/patch-openal-soft.cmake
    CMAKE_ARGS ${AUDIO_ARGS} -DALSOFT_EAX=ON -DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_TESTS=OFF
      -DALSOFT_INSTALL=OFF -DALSOFT_UPDATE_BUILD_VERSION=OFF -DALSOFT_ENABLE_MODULES=OFF
      # (the toolchain's checks compile without linking: no Unix libraries to find on Windows)
      -DHAVE_LIBATOMIC=0 -DHAVE_LIBM=0 -DHAVE_LIBRT=0 -DHAVE_LIBDL=0 -DCMAKE_HAVE_PTHREADS_CREATE=0
      -DCMAKE_HAVE_PTHREAD_CREATE=0
    INSTALL_COMMAND ${CMAKE_COMMAND} -E copy <BINARY_DIR>/OpenAL32.dll ${CMAKE_BINARY_DIR}/dsoal-aldrv.dll
      COMMAND ${CMAKE_COMMAND} -E copy <SOURCE_DIR>/COPYING ${CMAKE_BINARY_DIR}/dsoal-aldrv-COPYING.txt)
  ExternalProject_Add(dsoal  # (kcat/dsoal has no release tags: a pinned commit of master)
    URL https://github.com/kcat/dsoal/archive/e11128250439d586483ee6598d1670ab52ab5e37.tar.gz
    URL_HASH SHA256=b55fe3845f0dc07082f56d4703ffe81f73b19f37f91159fa501ebc6d278bdab0
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    CMAKE_ARGS ${AUDIO_ARGS} -DDSOAL_UPDATE_BUILD_VERSION=OFF
    INSTALL_COMMAND ${CMAKE_COMMAND} -E copy <BINARY_DIR>/dsound.dll ${CMAKE_BINARY_DIR}/dsoal.dll
      COMMAND ${CMAKE_COMMAND} -E copy <SOURCE_DIR>/LICENSE ${CMAKE_BINARY_DIR}/dsoal-LICENSE.txt)
endif()

# MinHook (BSD-2-Clause, with the HDE32 length disassembler, BSD): detours with trampolines on the game's functions.
FetchContent_Declare(minhook
  URL https://github.com/TsudaKageyu/minhook/archive/refs/tags/v1.3.4.tar.gz
  URL_HASH SHA256=1aebeae4ca898330c507860acc2fca2eb335fe446a3a2b8444c3bf8b2660a14e
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR no-cmake)  # (sources only: built below with the mod's flags)
FetchContent_MakeAvailable(minhook)
add_library(minhook STATIC ${minhook_SOURCE_DIR}/src/buffer.c ${minhook_SOURCE_DIR}/src/hook.c
            ${minhook_SOURCE_DIR}/src/trampoline.c ${minhook_SOURCE_DIR}/src/hde/hde32.c)
target_include_directories(minhook PUBLIC ${minhook_SOURCE_DIR}/include)

# The mod: src/mod (entry, hooks), src/modern (the features), src/game (the game's structures the features read). The
# features build once (ReContractsModCore) for the release DLL and for the test DLL (build/tests/dinput8.dll: the same
# mod with the features' self-tests and their runner, RECONTRACTS_SELFTESTS; tools/selftests.sh runs it).
file(GLOB_RECURSE MOD_SOURCES CONFIGURE_DEPENDS src/mod/*.cpp src/modern/*.cpp)
list(FILTER MOD_SOURCES EXCLUDE REGEX "(_selftest|/dllmain)\\.cpp$")
add_library(ReContractsModCore OBJECT ${MOD_SOURCES} src/log.cpp)
target_compile_features(ReContractsModCore PUBLIC cxx_std_17)
target_include_directories(ReContractsModCore PUBLIC src src/game)
target_link_libraries(ReContractsModCore PUBLIC SDL3::SDL3-static minhook)
target_compile_definitions(ReContractsModCore PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  # The game's structures are byte-packed engine structs (offsetof checks), and it tests `this` against null.
  target_compile_options(ReContractsModCore PUBLIC /clang:-fno-delete-null-pointer-checks /clang:-Wno-invalid-offsetof)
endif()
# Renderer=Vulkan: the GLSL under src/modern/shaders as SPIR-V words (glslc -mfmt=c), included as <name>.inc.
find_program(GLSLC glslc HINTS ${CMAKE_SOURCE_DIR}/.toolchain/bin /opt/homebrew/bin "$ENV{ProgramFiles}/shaderc/bin" "$ENV{VULKAN_SDK}/Bin" REQUIRED)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/shaders)
file(GLOB SHADER_SOURCES CONFIGURE_DEPENDS src/modern/shaders/*.vert src/modern/shaders/*.frag)
foreach(shader ${SHADER_SOURCES})
  get_filename_component(name ${shader} NAME)
  set(spirv ${CMAKE_BINARY_DIR}/shaders/${name}.inc)
  add_custom_command(OUTPUT ${spirv} COMMAND ${GLSLC} -O -mfmt=c -o ${spirv} ${shader} DEPENDS ${shader} VERBATIM)
  target_sources(ReContractsModCore PRIVATE ${spirv})
endforeach()
target_include_directories(ReContractsModCore PRIVATE ${CMAKE_BINARY_DIR}/shaders)

add_library(ReContractsMod SHARED src/mod/dllmain.cpp src/mod/exports.def)
set_target_properties(ReContractsMod PROPERTIES OUTPUT_NAME dinput8 PREFIX "")
target_link_libraries(ReContractsMod PRIVATE ReContractsModCore)
target_link_options(ReContractsMod PRIVATE "/MAP:${CMAKE_BINARY_DIR}/dinput8.map")

file(GLOB_RECURSE MOD_SELFTESTS CONFIGURE_DEPENDS src/modern/*_selftest.cpp)
add_library(ReContractsModTests SHARED src/mod/dllmain.cpp src/mod/exports.def ${MOD_SELFTESTS} src/test/selftest.cpp
            src/testing/fakeobject.cpp)
set_target_properties(ReContractsModTests PROPERTIES OUTPUT_NAME dinput8 PREFIX ""
                      RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
target_link_libraries(ReContractsModTests PRIVATE ReContractsModCore)
target_compile_definitions(ReContractsModTests PRIVATE RECONTRACTS_SELFTESTS)
target_link_options(ReContractsModTests PRIVATE "/MAP:${CMAKE_BINARY_DIR}/tests/dinput8.map")

# ReContractsConfig: the same key table as the mod, as a small console editor (no game files, no SDL).
add_executable(ReContractsConfig src/configtool.cpp src/configedit.cpp src/modern/config.cpp src/log.cpp)
set_target_properties(ReContractsConfig PROPERTIES OUTPUT_NAME ReContractsConfig)
target_compile_features(ReContractsConfig PRIVATE cxx_std_17)
target_include_directories(ReContractsConfig PRIVATE src)
target_compile_definitions(ReContractsConfig PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)

# ReContractsSettings: the main settings in a window (Win32 controls), the same key table and checks (configedit).
add_executable(ReContractsSettings WIN32 src/settingstool.cpp src/configedit.cpp src/modern/config.cpp src/log.cpp)
target_compile_features(ReContractsSettings PRIVATE cxx_std_17)
target_include_directories(ReContractsSettings PRIVATE src)
target_compile_definitions(ReContractsSettings PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_link_options(ReContractsSettings PRIVATE /MANIFEST:EMBED)
target_link_libraries(ReContractsSettings PRIVATE SDL3::SDL3-static)  # (the gamepad)
