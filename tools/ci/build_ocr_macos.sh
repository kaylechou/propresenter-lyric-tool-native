#!/usr/bin/env bash
# Build ocr/bin/tesseract as a universal (arm64 + x86_64) binary for
# macOS CI, from pinned sources, statically linked.
#
# Why not Homebrew: the macos-15 runner is arm64, its bottles are
# arm64-only, and the app ships universal -- Intel Macs would get an
# OCR binary they cannot exec. Why per-arch + lipo instead of one
# universal CMake build: libjpeg-turbo/libwebp SIMD detection and
# libpng NEON/SSE selection key off the host processor and break or
# silently misbuild in a universal build; two single-arch static
# builds (SIMD off, correctness over codec speed) + lipo is boring
# and deterministic. Static linking means no ocr/lib/*.dylib and no
# rpath fixups: the only dynamic deps left are macOS system libs,
# asserted with otool below.
#
# Layout produced (resolveTesseract, macOS): ocr/bin/tesseract;
# tessdata/ and LICENSE files are added afterwards by
# fetch_ocr_data.py. ocr/ is gitignored and CI-generated.
set -euo pipefail

TESSERACT_VERSION="${OCR_TESSERACT_VERSION:-5.5.3}"
LEPTONICA_VERSION="${OCR_LEPTONICA_VERSION:-1.87.0}"
LIBPNG_VERSION="${OCR_LIBPNG_VERSION:-1.6.44}"
LIBJPEG_TURBO_VERSION="${OCR_LIBJPEG_TURBO_VERSION:-3.0.4}"
LIBTIFF_VERSION="${OCR_LIBTIFF_VERSION:-4.7.0}"
LIBWEBP_VERSION="${OCR_LIBWEBP_VERSION:-1.4.0}"
DEPLOYMENT_TARGET="12.0"   # matches Qt 6.8 minimum macOS

DEST="${OCR_DEST:-$PWD/ocr}"
WORK="${RUNNER_TEMP:-/tmp}/ocr-mac"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

echo "== OCR macOS universal build =="
echo "tesseract=$TESSERACT_VERSION leptonica=$LEPTONICA_VERSION"
echo "libpng=$LIBPNG_VERSION libjpeg-turbo=$LIBJPEG_TURBO_VERSION libtiff=$LIBTIFF_VERSION libwebp=$LIBWEBP_VERSION"
echo "dest=$DEST work=$WORK jobs=$JOBS"
uname -m; sw_vers -productVersion; cmake --version | head -1

rm -rf "$WORK"
mkdir -p "$WORK/src" "$DEST/bin"

fetch() {  # name url
  local name="$1" url="$2"
  echo "-- download $name: $url"
  curl -fL --retry 3 --retry-delay 5 -o "$WORK/src/$name.tar.gz" "$url"
  shasum -a 256 "$WORK/src/$name.tar.gz"
  tar -xzf "$WORK/src/$name.tar.gz" -C "$WORK/src"
}

fetch libpng        "https://github.com/pnggroup/libpng/archive/refs/tags/v${LIBPNG_VERSION}.tar.gz"
fetch libjpeg-turbo "https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/${LIBJPEG_TURBO_VERSION}/libjpeg-turbo-${LIBJPEG_TURBO_VERSION}.tar.gz"
fetch libtiff       "https://download.osgeo.org/libtiff/tiff-${LIBTIFF_VERSION}.tar.gz"
fetch libwebp       "https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-${LIBWEBP_VERSION}.tar.gz"
fetch leptonica     "https://github.com/DanBloomberg/leptonica/archive/refs/tags/${LEPTONICA_VERSION}.tar.gz"
fetch tesseract     "https://github.com/tesseract-ocr/tesseract/archive/refs/tags/${TESSERACT_VERSION}.tar.gz"

# pkg-config must report Libs.private (--static) or the final static
# link misses codec libs that only appear there (lept.pc etc.).
# Restrict its search path per-arch below so Homebrew .pc files for
# arm64-only bottles can never leak into either slice.
REAL_PKG_CONFIG="$(command -v pkg-config || true)"
if [ -n "$REAL_PKG_CONFIG" ]; then
  printf '#!/bin/sh\nexec "%s" --static "$@"\n' "$REAL_PKG_CONFIG" > "$WORK/pkg-config-static"
  chmod +x "$WORK/pkg-config-static"
  export PKG_CONFIG="$WORK/pkg-config-static"
  echo "pkg-config wrapper: $PKG_CONFIG -> $REAL_PKG_CONFIG --static"
else
  echo "::warning::pkg-config not found; relying on CMake package configs only"
fi

# libtiff's installed config exports a CMath::CMath link dependency
# but ships no FindCMath module; leptonica's generate step then fails
# ("Target leptonica links to CMath::CMath but target not found",
# CI run 49750292555). Provide the module: on macOS libm is in libSystem.
mkdir -p "$WORK/cmake-modules"
cat > "$WORK/cmake-modules/FindCMath.cmake" <<'EOF'
if(NOT TARGET CMath::CMath)
  add_library(CMath::CMath INTERFACE IMPORTED)
  target_link_libraries(CMath::CMath INTERFACE m)
endif()
set(CMath_FOUND TRUE)
EOF

build_one() {  # arch name srcdir [extra cmake args...]
  local arch="$1" name="$2" src="$3"; shift 3
  local prefix="$WORK/prefix-$arch"
  echo "-- build $name ($arch)"
  # CMAKE_IGNORE_PREFIX_PATH keeps Homebrew (arm64 bottles) out of
  # find_package; zlib comes from the macOS SDK (universal .tbd).
  cmake -S "$src" -B "$WORK/build-$arch-$name" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$arch" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="$DEPLOYMENT_TARGET" \
    -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DCMAKE_PREFIX_PATH="$prefix" \
    -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
    -DCMAKE_MODULE_PATH="$WORK/cmake-modules" \
    -DCMAKE_INSTALL_LIBDIR=lib \
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    -DBUILD_SHARED_LIBS=OFF \
    "$@"
  cmake --build "$WORK/build-$arch-$name" --parallel "$JOBS"
  cmake --install "$WORK/build-$arch-$name"
}

build_arch() {  # arch
  local arch="$1"
  local prefix="$WORK/prefix-$arch"
  mkdir -p "$prefix"
  export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig:$prefix/share/pkgconfig"
  export PKG_CONFIG_PATH=""
  # Non-empty seed: macOS /bin/bash is 3.2, where "${empty[@]}"
  # under set -u is an unbound-variable error.
  local cross=(-DLYRICTOOL_OCR_ARCH="$arch")
  if [ "$arch" != "$(uname -m)" ]; then
    # Cross slice: tell CMake the target processor so arch-keyed
    # feature defaults (libpng NEON/SSE etc.) follow the slice,
    # not the arm64 host.
    # -DCMAKE_SYSTEM_PROCESSOR alone is overwritten by CMake's
    # Darwin platform init from the arm64 host (tesseract then
    # enables NEON for the x86_64 slice and fails to link);
    # a toolchain file is the supported way to pin it.
    cat > "$WORK/toolchain-$arch.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR $arch)
EOF
    cross+=(-DCMAKE_TOOLCHAIN_FILE="$WORK/toolchain-$arch.cmake")
    # Xcode 16 SDK math.h declares _Float16 functions unguarded;
    # x86_64 clang rejects them without F16C enabled (libwebp
    # sharpyuv_csp.c, CI run 49755301802). F16C is Ivy Bridge+.
    # Apple clang has no _Float16 on x86_64 at all, yet Xcode 16 SDK
    # math.h declares _Float16 functions; mapping the type to float
    # (declarations unused by libwebp) lets it
    # parse. Flag only for libwebp: global C_FLAGS hit host tools.
  fi

  build_one "$arch" libpng "$WORK/src/libpng-$LIBPNG_VERSION" "${cross[@]}" \
    -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_FRAMEWORK=OFF -DPNG_TESTS=OFF \
    -DPNG_HARDWARE_OPTIMIZATIONS=OFF -DSKIP_INSTALL_PROGRAMS=ON
  build_one "$arch" libjpeg-turbo "$WORK/src/libjpeg-turbo-$LIBJPEG_TURBO_VERSION" "${cross[@]}" \
    -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF \
    -DWITH_TURBOJPEG=OFF -DWITH_JAVA=OFF
  build_one "$arch" libtiff "$WORK/src/tiff-$LIBTIFF_VERSION" "${cross[@]}" \
    -Dtiff-tools=OFF -Dtiff-tests=OFF -Dtiff-contrib=OFF -Dtiff-docs=OFF \
    -Djpeg=ON -Dzlib=ON -Dwebp=OFF -Dzstd=OFF -Dlzma=OFF -Djbig=OFF \
    -Dlibdeflate=OFF -Dcxx=OFF
  local webp_flags=(-DLYRICTOOL_OCR_ARCH="$arch" -DWEBP_ENABLE_SIMD=OFF)
  if [ "$arch" = "x86_64" ]; then webp_flags+=("-DCMAKE_C_FLAGS=-D_Float16=float" -DWEBP_ENABLE_SIMD=ON); fi
  build_one "$arch" libwebp "$WORK/src/libwebp-$LIBWEBP_VERSION" "${cross[@]}" "${webp_flags[@]}" \
    -DWEBP_BUILD_EXTRAS=OFF \
    -DWEBP_BUILD_ANIM_UTILS=OFF -DWEBP_BUILD_CWEBP=OFF \
    -DWEBP_BUILD_DWEBP=OFF -DWEBP_BUILD_GIF2WEBP=OFF \
    -DWEBP_BUILD_IMG2WEBP=OFF -DWEBP_BUILD_VWEBP=OFF \
    -DWEBP_BUILD_WEBPINFO=OFF -DWEBP_BUILD_WEBPMUX=OFF
  # gif/jp2k off: app image import is png/jpg/bmp/tif/webp/gif;
  # gif OCR on macOS is a known gap (Windows bundle includes giflib),
  # jp2k is not an import format at all. See OCR_PACKAGING.md.
  build_one "$arch" leptonica "$WORK/src/leptonica-$LEPTONICA_VERSION" "${cross[@]}" \
    -DSW_BUILD=OFF -DBUILD_PROG=OFF \
    -DENABLE_PNG=ON -DENABLE_JPEG=ON -DENABLE_TIFF=ON -DENABLE_WEBP=ON \
    -DENABLE_GIF=OFF -DENABLE_JP2K=OFF
  # LeptonicaConfig only find_dependency()s OpenJPEG/WebP, but its
  # exported target interface references ZLIB::ZLIB/JPEG::JPEG (via
  # libtiff); tesseract's try_run scratch project then fails to
  # generate (CI run 49751576776). Inject the missing dependencies.
  python3 - "$prefix/lib/cmake/leptonica/LeptonicaConfig.cmake" <<'PYEOF'
import sys
path = sys.argv[1]
s = open(path).read()
inject = ("include(CMakeFindDependencyMacro)\n"
          "find_dependency(ZLIB)\n"
          "find_dependency(JPEG)\n"
          "find_dependency(CMath)\n"
          "find_dependency(WebP CONFIG)\n"
          "find_dependency(PNG CONFIG)\n"
          "find_dependency(Tiff CONFIG)\n")
marker = "include(${CMAKE_CURRENT_LIST_DIR}/LeptonicaTargets.cmake)"
assert marker in s and "find_dependency(ZLIB)" not in s
open(path, "w").write(s.replace(marker, inject + marker))
print("patched", path)
PYEOF
  build_one "$arch" tesseract "$WORK/src/tesseract-$TESSERACT_VERSION" "${cross[@]}" \
    -DBUILD_TRAINING_TOOLS=OFF -DBUILD_TESTS=OFF \
    -DOPENMP_BUILD=OFF -DDISABLE_CURL=ON -DGRAPHICS_DISABLED=ON \
    -DLEPT_TIFF_RESULT=0

  test -x "$prefix/bin/tesseract"
  echo "-- $arch tesseract built: $(lipo -archs "$prefix/bin/tesseract")"
}

build_arch arm64
build_arch x86_64

NATIVE_ARCH="$(uname -m)"
echo "-- native slice smoke ($NATIVE_ARCH runner)"
"$WORK/prefix-$NATIVE_ARCH/bin/tesseract" --version
echo "-- other slice smoke via Rosetta/arch (best-effort)"
OTHER_ARCH=arm64; [ "$NATIVE_ARCH" = arm64 ] && OTHER_ARCH=x86_64
if arch -$OTHER_ARCH "$WORK/prefix-$OTHER_ARCH/bin/tesseract" --version; then
  echo "$OTHER_ARCH slice runs here"
else
  echo "::warning::$OTHER_ARCH slice did not run here; arch presence still asserted via lipo"
fi

echo "-- lipo universal -> $DEST/bin/tesseract"
lipo -create \
  "$WORK/prefix-arm64/bin/tesseract" \
  "$WORK/prefix-x86_64/bin/tesseract" \
  -output "$DEST/bin/tesseract"
strip "$DEST/bin/tesseract"
chmod +x "$DEST/bin/tesseract"
# Ad-hoc sign now (arm64 code must be signed to exec at all); the
# install step re-signs in the bundle before macdeployqt seals it
# (app/CMakeLists.txt), so the shipped copy is signed either way.
codesign --force --sign - "$DEST/bin/tesseract"
codesign --verify --verbose "$DEST/bin/tesseract"

ARCHS="$(lipo -archs "$DEST/bin/tesseract")"
echo "universal archs: $ARCHS"
case "$ARCHS" in *arm64*) ;; *) echo "missing arm64 slice"; exit 1;; esac
case "$ARCHS" in *x86_64*) ;; *) echo "missing x86_64 slice"; exit 1;; esac

echo "-- dynamic deps (must be macOS system libs only)"
otool -L "$DEST/bin/tesseract"
# otool prints one header line per arch slice ("path (architecture
# arm64):"); exclude those, every remaining line must be a system lib.
if otool -L "$DEST/bin/tesseract" | grep -vE '^[[:space:]]+(/usr/lib/|/System/)|\(architecture|:[[:space:]]*$'; then
  echo "non-system dynamic dependency leaked into static build"
  exit 1
fi

"$DEST/bin/tesseract" --version
ls -lh "$DEST/bin/tesseract"
du -sh "$DEST"
