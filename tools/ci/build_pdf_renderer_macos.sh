#!/usr/bin/env bash
# Build bundled pdftoppm (Poppler) for macOS CI from pinned source,
# statically linked, universal (arm64+x86_64) -- same approach as
# build_ocr_macos.sh (Homebrew bottles are arm64-only and would leave
# Intel Macs without a renderer). Same Poppler version as the Windows
# prebuilt bundle (fetch_pdf_renderer.py).
#
# Layout produced (core resolvePdfRenderer, macOS):
#   ocr/bin/pdftoppm        (universal, static, system libs only)
#   ocr/share/poppler/      (poppler-data language packs; without
#                            them rendering drops Chinese glyphs of
#                            subset-font sheets -- 2026-12-29)
#   ocr/LICENSE-poppler.txt (GPL COPYING; separate process, not linked)
#   ocr/LICENSE-poppler-adobe.txt / -gpl2.txt (data licenses)
#   ocr/LICENSE-freetype.txt
# Upstream poppler hardcodes its datadir to the build prefix, which
# does not exist on user machines; we patch GlobalParams.cc so the
# datadir is <exe-dir>/../share/poppler (ocr/share/poppler).
#
# Feature cuts (scanned-PDF page rendering is the only job):
# fontconfig off (FONT_CONFIGURATION=generic; display-font substitution
# for text PDFs is weaker, image PDFs unaffected), LCMS/NSS/GPGME/
# curl/Boost/cpp/glib/Qt wrappers off, JPX decoder none (JPEG2000
# image PDFs will not render; DCT/JPEG via libjpeg-turbo on).
# CMake option set validated locally on Linux 2026-12-17 (pdftoppm
# 24.08.0 built + rendered smoke PDF); macOS slices are CI-verified.
set -euo pipefail

POPPLER_VERSION="${PDF_RENDERER_VERSION:-24.08.0}"
POPPLER_SHA256="${PDF_RENDERER_SRC_SHA256:-97453fbddf0c9a9eafa0ea45ac710d3d49bcf23a62e864585385d3c0b4403174}"
POPPLER_DATA_VERSION="${PDF_RENDERER_DATA_VERSION:-0.4.12}"
POPPLER_DATA_SHA256="${PDF_RENDERER_DATA_SHA256:-c835b640a40ce357e1b83666aabd95edffa24ddddd49b8daff63adb851cdab74}"
FREETYPE_VERSION="${FREETYPE_VERSION:-2.13.3}"
FREETYPE_SHA256="${FREETYPE_SHA256:-0550350666d427c74daeb85d5ac7bb353acba5f76956395995311a9c6f063289}"
LIBPNG_VERSION="${OCR_LIBPNG_VERSION:-1.6.44}"
LIBJPEG_TURBO_VERSION="${OCR_LIBJPEG_TURBO_VERSION:-3.0.4}"
DEPLOYMENT_TARGET="12.0"

DEST="${OCR_DEST:-$PWD/ocr}"
WORK="${RUNNER_TEMP:-/tmp}/pdf-mac"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

echo "== pdftoppm macOS universal build =="
echo "poppler=$POPPLER_VERSION freetype=$FREETYPE_VERSION libpng=$LIBPNG_VERSION libjpeg-turbo=$LIBJPEG_TURBO_VERSION"
echo "dest=$DEST work=$WORK jobs=$JOBS"

rm -rf "$WORK"
mkdir -p "$WORK/src" "$DEST/bin"

fetch() {  # name url [sha256]
  local name="$1" url="$2" sha="${3:-}"
  echo "-- download $name: $url"
  curl -fL --retry 3 --retry-delay 5 -o "$WORK/src/$name.tar" "$url"
  local got
  got="$(shasum -a 256 "$WORK/src/$name.tar" | awk '{print $1}')"
  echo "   sha256=$got"
  if [ -n "$sha" ] && [ "$got" != "$sha" ]; then
    echo "sha256 mismatch for $name: expected $sha" >&2
    exit 1
  fi
  tar -xf "$WORK/src/$name.tar" -C "$WORK/src"
}

fetch libpng "https://github.com/pnggroup/libpng/archive/refs/tags/v${LIBPNG_VERSION}.tar.gz"
fetch libjpeg-turbo "https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/${LIBJPEG_TURBO_VERSION}/libjpeg-turbo-${LIBJPEG_TURBO_VERSION}.tar.gz"
fetch freetype "https://download.savannah.gnu.org/releases/freetype/freetype-${FREETYPE_VERSION}.tar.xz" "$FREETYPE_SHA256"
fetch poppler "https://poppler.freedesktop.org/poppler-${POPPLER_VERSION}.tar.xz" "$POPPLER_SHA256"
fetch poppler-data "https://poppler.freedesktop.org/poppler-data-${POPPLER_DATA_VERSION}.tar.gz" "$POPPLER_DATA_SHA256"

# Relocatable datadir patch (see header): upstream only does this on
# Windows (ENABLE_RELOCATABLE); on macOS POPPLER_DATADIR is the CI
# build prefix. Insert an __APPLE__ branch computing
# <exe-dir>/../share/poppler via _NSGetExecutablePath.
python3 - "$WORK/src/poppler-$POPPLER_VERSION/poppler/GlobalParams.cc" <<'PYEOF'
import pathlib, sys
p = pathlib.Path(sys.argv[1]); s = p.read_text()
anchor = "#else\n#    define POPPLER_FONTSDIR nullptr"
assert anchor in s, "GlobalParams.cc anchor not found; re-check patch"
patch = """#elif defined(__APPLE__)
#    include <mach-o/dyld.h>
#    include <limits.h>
static const char *get_poppler_datadir_apple(void)
{
    static std::string retval;
    static bool beenhere = false;
    if (!beenhere) {
        char buf[PATH_MAX];
        uint32_t size = sizeof(buf);
        if (_NSGetExecutablePath(buf, &size) == 0) {
            retval = buf;
            const std::string::size_type slash = retval.rfind('/');
            if (slash != std::string::npos) retval.erase(slash);
            retval += "/../share/poppler";
        } else {
            retval = POPPLER_DATADIR;
        }
        beenhere = true;
    }
    return retval.c_str();
}
#    undef POPPLER_DATADIR
#    define POPPLER_DATADIR get_poppler_datadir_apple()
#    define POPPLER_FONTSDIR nullptr
"""
s = s.replace(anchor, patch + anchor, 1)
p.write_text(s)
print("patched GlobalParams.cc relocatable datadir (apple)")
PYEOF

REAL_PKG_CONFIG="$(command -v pkg-config || true)"
if [ -n "$REAL_PKG_CONFIG" ]; then
  printf '#!/bin/sh\nexec "%s" --static "$@"\n' "$REAL_PKG_CONFIG" > "$WORK/pkg-config-static"
  chmod +x "$WORK/pkg-config-static"
  export PKG_CONFIG="$WORK/pkg-config-static"
fi

build_one() {  # arch name srcdir [extra cmake args...]
  local arch="$1" name="$2" src="$3"; shift 3
  local prefix="$WORK/prefix-$arch"
  echo "-- build $name ($arch)"
  cmake -S "$src" -B "$WORK/build-$arch-$name" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$arch" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="$DEPLOYMENT_TARGET" \
    -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DCMAKE_PREFIX_PATH="$prefix" \
    -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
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
  local cross=(-DLYRICTOOL_PDF_ARCH="$arch")
  if [ "$arch" != "$(uname -m)" ]; then
    cat > "$WORK/toolchain-$arch.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR $arch)
EOF
    cross+=(-DCMAKE_TOOLCHAIN_FILE="$WORK/toolchain-$arch.cmake")
  fi

  build_one "$arch" libpng "$WORK/src/libpng-$LIBPNG_VERSION" "${cross[@]}" \
    -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_FRAMEWORK=OFF -DPNG_TESTS=OFF \
    -DPNG_HARDWARE_OPTIMIZATIONS=OFF -DSKIP_INSTALL_PROGRAMS=ON
  build_one "$arch" libjpeg-turbo "$WORK/src/libjpeg-turbo-$LIBJPEG_TURBO_VERSION" "${cross[@]}" \
    -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF \
    -DWITH_TURBOJPEG=OFF -DWITH_JAVA=OFF
  build_one "$arch" freetype "$WORK/src/freetype-$FREETYPE_VERSION" "${cross[@]}" \
    -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_BZIP2=ON \
    -DFT_DISABLE_PNG=ON
  build_one "$arch" poppler "$WORK/src/poppler-$POPPLER_VERSION" "${cross[@]}" \
    -DENABLE_UTILS=ON -DENABLE_CPP=OFF -DENABLE_GLIB=OFF \
    -DENABLE_QT5=OFF -DENABLE_QT6=OFF -DENABLE_LCMS=OFF \
    -DENABLE_LIBCURL=OFF -DENABLE_LIBTIFF=OFF -DENABLE_NSS3=OFF \
    -DENABLE_GPGME=OFF -DENABLE_BOOST=OFF \
    -DENABLE_LIBOPENJPEG=none -DENABLE_DCTDECODER=libjpeg \
    -DFONT_CONFIGURATION=generic \
    -DBUILD_GTK_TESTS=OFF -DBUILD_QT5_TESTS=OFF -DBUILD_QT6_TESTS=OFF \
    -DBUILD_CPP_TESTS=OFF -DBUILD_MANUAL_TESTS=OFF \
    -DENABLE_GOBJECT_INTROSPECTION=OFF

  test -x "$prefix/bin/pdftoppm"
  echo "-- $arch pdftoppm built: $(lipo -archs "$prefix/bin/pdftoppm")"
}

build_arch arm64
build_arch x86_64

NATIVE_ARCH="$(uname -m)"
echo "-- native slice smoke ($NATIVE_ARCH runner)"
"$WORK/prefix-$NATIVE_ARCH/bin/pdftoppm" -v
echo "-- other slice smoke via Rosetta/arch (best-effort)"
OTHER_ARCH=arm64; [ "$NATIVE_ARCH" = arm64 ] && OTHER_ARCH=x86_64
if arch -$OTHER_ARCH "$WORK/prefix-$OTHER_ARCH/bin/pdftoppm" -v; then
  echo "$OTHER_ARCH slice runs here"
else
  echo "::warning::$OTHER_ARCH slice did not run here; arch presence still asserted via lipo"
fi

echo "-- lipo universal -> $DEST/bin/pdftoppm"
lipo -create \
  "$WORK/prefix-arm64/bin/pdftoppm" \
  "$WORK/prefix-x86_64/bin/pdftoppm" \
  -output "$DEST/bin/pdftoppm"
strip "$DEST/bin/pdftoppm"
chmod +x "$DEST/bin/pdftoppm"
codesign --force --sign - "$DEST/bin/pdftoppm"
codesign --verify --verbose "$DEST/bin/pdftoppm"

cp "$WORK/src/poppler-$POPPLER_VERSION/COPYING" "$DEST/LICENSE-poppler.txt"
# Language-pack data beside bin/ (patched datadir = ../share/poppler).
mkdir -p "$DEST/share/poppler"
for d in cMap cidToUnicode nameToUnicode unicodeMap; do
  cp -R "$WORK/src/poppler-data-$POPPLER_DATA_VERSION/$d" "$DEST/share/poppler/"
done
test -f "$DEST/share/poppler/cidToUnicode/Adobe-CNS1"
cp "$WORK/src/poppler-data-$POPPLER_DATA_VERSION/COPYING.adobe" "$DEST/LICENSE-poppler-adobe.txt"
cp "$WORK/src/poppler-data-$POPPLER_DATA_VERSION/COPYING.gpl2" "$DEST/LICENSE-poppler-gpl2.txt"
# Freetype license (FTL/GPL dual; ship the FTL text).
if [ -f "$WORK/src/freetype-$FREETYPE_VERSION/docs/FTL.TXT" ]; then
  cp "$WORK/src/freetype-$FREETYPE_VERSION/docs/FTL.TXT" "$DEST/LICENSE-freetype.txt"
elif [ -f "$WORK/src/freetype-$FREETYPE_VERSION/LICENSE.TXT" ]; then
  cp "$WORK/src/freetype-$FREETYPE_VERSION/LICENSE.TXT" "$DEST/LICENSE-freetype.txt"
else
  echo "::warning::freetype license file not found in source tree"
fi

ARCHS="$(lipo -archs "$DEST/bin/pdftoppm")"
echo "universal archs: $ARCHS"
case "$ARCHS" in *arm64*) ;; *) echo "missing arm64 slice"; exit 1;; esac
case "$ARCHS" in *x86_64*) ;; *) echo "missing x86_64 slice"; exit 1;; esac

echo "-- dynamic deps (must be macOS system libs only)"
otool -L "$DEST/bin/pdftoppm"
if otool -L "$DEST/bin/pdftoppm" | grep -vE '^[[:space:]]+(/usr/lib/|/System/)|\(architecture|:[[:space:]]*$'; then
  echo "non-system dynamic dependency leaked into static build"
  exit 1
fi

"$DEST/bin/pdftoppm" -v
ls -lh "$DEST/bin/pdftoppm"
