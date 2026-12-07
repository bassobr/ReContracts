#!/bin/sh
# The build toolchain inside the repository: everything goes to .toolchain/ (git-ignored), nothing to Homebrew,
# ~/.xwin or elsewhere on the machine. Remove it with `rm -rf .toolchain`.
#
#   .toolchain/llvm     clang-cl, lld-link, llvm-lib, llvm-rc, llvm-mt, clang-scan-deps (C++20 module scanning,
#                       which CMake runs for DSOAL) - official LLVM release, macOS arm64
#   .toolchain/cmake    CMake (official release)
#   .toolchain/bin      ninja, glslc (built here from shaderc's sources with Apple's clang), xwin
#   .toolchain/xwin     the MSVC CRT and Windows SDK for x86 (xwin splat)
#   .toolchain/xwin-cache  xwin's downloads (Microsoft's packages); can go once the splat is there
#   .toolchain/env.sh   `. .toolchain/env.sh` puts the tools on PATH
#
# xwin has no macOS release binary: it is built here with a Rust toolchain that lives in .toolchain/ only for that
# and is removed afterwards. The Windows SDK and CRT are Microsoft's; running this script accepts their licence
# (xwin --accept-license). An existing xwin cache saves the 1 GB download: XWIN_CACHE=<dir> (its dl/ is cloned,
# never changed).
#
# Needs: curl, tar, unzip, shasum, python3 and Xcode's command line tools (for glslc and xwin).
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
TC=$ROOT/.toolchain
DL=$TC/downloads
mkdir -p "$DL" "$TC/bin"

LLVM_VER=23.1.4
LLVM_PKG=LLVM-$LLVM_VER-macOS-ARM64
LLVM_SHA=5d3179db39adeca5b17a34d82708fe976bc60e055b05fe557878fb3fb64d39ef
CMAKE_VER=4.4.5
CMAKE_SHA=679e77a96b9ef9484cc6c1445255fc4f84206b48a65420efbedf16bdab55fbff
NINJA_VER=1.13.2
NINJA_SHA=c99048673aa765960a99cf10c6ddb9f1fad506099ff0a0e137ad8960a88f321b
# shaderc v2026.5 and the revisions its DEPS pins.
SHADERC_VER=v2026.5
GLSLANG_REV=d1af4663be4afac702c852479b233a93272165b9
SPIRV_TOOLS_REV=bae21b0eccf2959ae63addd37723403a30eb1070
SPIRV_HEADERS_REV=fb1379425b16e58dcbdda7be0f8604a7f5cdce78
XWIN_VER=0.10.0

# fetch URL FILE [SHA256]: download once into .toolchain/downloads, check the checksum when one is given.
fetch() {
  if [ ! -f "$DL/$2" ]; then
    echo "download $2"
    curl -fL --retry 3 -o "$DL/$2.part" "$1"
    mv "$DL/$2.part" "$DL/$2"
  fi
  if [ -n "${3:-}" ]; then
    echo "$3  $DL/$2" | shasum -a 256 -c - >/dev/null || { echo "checksum mismatch: $2" >&2; exit 1; }
  fi
}

# LLVM: only the tools the cross build uses and clang's own headers (the release is 1.5 GB packed).
if [ ! -x "$TC/llvm/bin/clang-cl" ]; then
  fetch "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM_VER/$LLVM_PKG.tar.xz" "$LLVM_PKG.tar.xz" "$LLVM_SHA"
  echo "unpack LLVM $LLVM_VER"
  mkdir -p "$TC/llvm"
  tar -xJf "$DL/$LLVM_PKG.tar.xz" -C "$TC/llvm" --strip-components 1 \
    "$LLVM_PKG/bin/clang" "$LLVM_PKG/bin/clang-${LLVM_VER%%.*}" "$LLVM_PKG/bin/clang-cl" "$LLVM_PKG/bin/lld" \
    "$LLVM_PKG/bin/lld-link" "$LLVM_PKG/bin/clang-scan-deps" "$LLVM_PKG/bin/llvm-ar" "$LLVM_PKG/bin/llvm-lib" \
    "$LLVM_PKG/bin/llvm-ranlib" "$LLVM_PKG/bin/llvm-rc" "$LLVM_PKG/bin/llvm-mt" "$LLVM_PKG/lib/clang"
fi

if [ ! -x "$TC/cmake/CMake.app/Contents/bin/cmake" ]; then
  fetch "https://github.com/Kitware/CMake/releases/download/v$CMAKE_VER/cmake-$CMAKE_VER-macos-universal.tar.gz" \
    "cmake-$CMAKE_VER-macos-universal.tar.gz" "$CMAKE_SHA"
  echo "unpack CMake $CMAKE_VER"
  mkdir -p "$TC/cmake"
  tar -xzf "$DL/cmake-$CMAKE_VER-macos-universal.tar.gz" -C "$TC/cmake" --strip-components 1
fi
CMAKE=$TC/cmake/CMake.app/Contents/bin/cmake

if [ ! -x "$TC/bin/ninja" ]; then
  fetch "https://github.com/ninja-build/ninja/releases/download/v$NINJA_VER/ninja-mac.zip" "ninja-$NINJA_VER-mac.zip" "$NINJA_SHA"
  unzip -oq "$DL/ninja-$NINJA_VER-mac.zip" -d "$TC/bin"
fi

# glslc: Google's prebuilt macOS builds are not reliably downloadable, so build it (a few minutes, once).
if [ ! -x "$TC/bin/glslc" ]; then
  fetch "https://github.com/google/shaderc/archive/refs/tags/$SHADERC_VER.tar.gz" "shaderc-$SHADERC_VER.tar.gz"
  fetch "https://github.com/KhronosGroup/glslang/archive/$GLSLANG_REV.tar.gz" "glslang-$GLSLANG_REV.tar.gz"
  fetch "https://github.com/KhronosGroup/SPIRV-Tools/archive/$SPIRV_TOOLS_REV.tar.gz" "spirv-tools-$SPIRV_TOOLS_REV.tar.gz"
  fetch "https://github.com/KhronosGroup/SPIRV-Headers/archive/$SPIRV_HEADERS_REV.tar.gz" "spirv-headers-$SPIRV_HEADERS_REV.tar.gz"
  SRC=$TC/shaderc-src
  rm -rf "$SRC" "$TC/shaderc-build"
  mkdir -p "$SRC/third_party/glslang" "$SRC/third_party/spirv-tools" "$SRC/third_party/spirv-headers"
  tar -xzf "$DL/shaderc-$SHADERC_VER.tar.gz" -C "$SRC" --strip-components 1
  tar -xzf "$DL/glslang-$GLSLANG_REV.tar.gz" -C "$SRC/third_party/glslang" --strip-components 1
  tar -xzf "$DL/spirv-tools-$SPIRV_TOOLS_REV.tar.gz" -C "$SRC/third_party/spirv-tools" --strip-components 1
  tar -xzf "$DL/spirv-headers-$SPIRV_HEADERS_REV.tar.gz" -C "$SRC/third_party/spirv-headers" --strip-components 1
  echo "build glslc (shaderc $SHADERC_VER)"
  # Apple's clang for the host tool, never the cross compiler of this project.
  "$CMAKE" -S "$SRC" -B "$TC/shaderc-build" -G Ninja -DCMAKE_MAKE_PROGRAM="$TC/bin/ninja" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER="$(xcrun --find clang)" -DCMAKE_CXX_COMPILER="$(xcrun --find clang++)" \
    -DSHADERC_SKIP_TESTS=ON -DSHADERC_SKIP_EXAMPLES=ON -DSHADERC_SKIP_COPYRIGHT_CHECK=ON \
    -DSPIRV_SKIP_TESTS=ON -DSPIRV_SKIP_EXECUTABLES=ON -DSPIRV_WERROR=OFF -DENABLE_GLSLANG_BINARIES=OFF \
    -DGLSLANG_TESTS=OFF -Wno-deprecated >/dev/null
  # (No SHADERC_SKIP_INSTALL: it drops SPIRV-Tools' install rules but not glslang's, and the configure fails.
  # Nothing is installed anyway: only glslc is built and copied.)
  "$TC/bin/ninja" -C "$TC/shaderc-build" glslc_exe
  cp "$TC/shaderc-build/glslc/glslc" "$TC/bin/glslc"
  rm -rf "$SRC" "$TC/shaderc-build"
fi

# xwin, built with a Rust toolchain that exists only for this step.
if [ ! -x "$TC/bin/xwin" ]; then
  fetch "https://static.rust-lang.org/rustup/dist/aarch64-apple-darwin/rustup-init" rustup-init
  chmod +x "$DL/rustup-init"
  echo "build xwin $XWIN_VER (temporary Rust toolchain in .toolchain/rust)"
  RUSTUP_HOME="$TC/rust/rustup" CARGO_HOME="$TC/rust/cargo" \
    "$DL/rustup-init" -y --no-modify-path --profile minimal --default-toolchain stable >/dev/null
  RUSTUP_HOME="$TC/rust/rustup" CARGO_HOME="$TC/rust/cargo" \
    "$TC/rust/cargo/bin/cargo" install xwin --version "$XWIN_VER" --locked --root "$TC/rust/xwin"
  cp "$TC/rust/xwin/bin/xwin" "$TC/bin/xwin"
  rm -rf "$TC/rust"
fi

# The Windows SDK and CRT for x86 (xwin splat). A given cache is cloned (clonefile: no extra space) so that xwin
# never changes it.
if [ ! -f "$TC/xwin/sdk/lib/um/x86/kernel32.lib" ]; then
  # Only its downloads: a splat moves the files out of unpack/, so an old unpack/ is incomplete.
  if [ ! -d "$TC/xwin-cache/dl" ]; then
    SRC_CACHE=${XWIN_CACHE:-}
    if [ -n "$SRC_CACHE" ] && [ -d "$SRC_CACHE/dl" ]; then
      echo "reuse the xwin downloads in $SRC_CACHE"
      mkdir -p "$TC/xwin-cache"
      cp -c -R "$SRC_CACHE/dl" "$TC/xwin-cache/dl" 2>/dev/null || cp -R "$SRC_CACHE/dl" "$TC/xwin-cache/dl"
    fi
  fi
  rm -rf "$TC/xwin-cache/unpack"
  # Pin the Visual Studio manifest the cache was made with, so that its packages are reused.
  MANIFEST=
  [ -f "$TC/xwin-cache/dl/manifest_17.json" ] && MANIFEST="--manifest $TC/xwin-cache/dl/manifest_17.json"
  rm -rf "$TC/xwin.part"
  # shellcheck disable=SC2086
  "$TC/bin/xwin" --accept-license --arch x86 --cache-dir "$TC/xwin-cache" $MANIFEST splat --output "$TC/xwin.part"
  for f in crt/include/vcruntime.h crt/lib/x86/msvcrt.lib crt/lib/x86/libcmt.lib sdk/include/ucrt/stdio.h \
           sdk/include/um/windows.h sdk/include/shared/minwindef.h sdk/lib/um/x86/kernel32.lib sdk/lib/ucrt/x86/ucrt.lib; do
    [ -f "$TC/xwin.part/$f" ] || { echo "splat incomplete, missing $f" >&2; exit 1; }
  done
  rm -rf "$TC/xwin" "$TC/xwin-cache/unpack"
  mv "$TC/xwin.part" "$TC/xwin"
fi

cat > "$TC/env.sh" <<EOF
# . .toolchain/env.sh : the project's own build tools first on PATH.
export PATH="$TC/bin:$TC/llvm/bin:$TC/cmake/CMake.app/Contents/bin:\$PATH"
EOF

echo
echo "toolchain ready in $TC"
"$CMAKE" --version | head -1
echo "ninja $("$TC/bin/ninja" --version)"
"$TC/llvm/bin/clang-cl" --version | head -1
"$TC/bin/glslc" --version | head -1
echo "downloads kept in $DL (delete them to save space: rm -rf .toolchain/downloads)"
