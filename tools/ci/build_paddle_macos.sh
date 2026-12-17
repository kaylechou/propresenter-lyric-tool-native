#!/usr/bin/env bash
# Build bundled paddle_ocr for macOS CI: fetch pinned PP-OCRv4 ONNX
# models + ONNX Runtime universal2 (fetch_paddle_ocr.py, sha256
# checked), compile tools/ci/paddle_ocr.cpp as universal
# (arm64+x86_64), stage into ocr/.
# Layout (core resolvePaddleOcr, macOS):
#   ocr/bin/paddle_ocr            (universal, rpath @executable_path/../lib)
#   ocr/lib/libonnxruntime.1.<ver>.dylib (+ libonnxruntime.1.dylib /
#           libonnxruntime.dylib symlinks; install name is @rpath/...)
#   ocr/paddle/models/{det,rec}.onnx + ppocr_keys_v1.txt
#   ocr/LICENSE-{paddleocr,rapidocr,onnxruntime}.txt
# Ad-hoc signing happens at install time (app/CMakeLists.txt signs
# bin/paddle_ocr and lib/*.dylib before macdeployqt seals the bundle);
# we also sign here so the pre-package smoke runs on the runner.
set -euo pipefail

ORT_VERSION="${ORT_VERSION:-1.20.1}"
ROOT="$PWD"
WORK="${RUNNER_TEMP:-/tmp}/paddle-mac"
mkdir -p "$WORK" "$ROOT/ocr/bin" "$ROOT/ocr/lib"

python3 "$ROOT/tools/ci/fetch_paddle_ocr.py" \
  --dest "$ROOT/ocr" --work "$WORK" --platform macos
ORT_ROOT="$(cat "$WORK/ort-root.txt")"
echo "onnxruntime root: $ORT_ROOT"
ls -l "$ORT_ROOT/lib"

# Copy the real dylib + version symlinks (preserve link structure;
# a followed copy would triple ~54 MB and break the install name).
for f in "$ORT_ROOT"/lib/libonnxruntime*.dylib; do
  base="$(basename "$f")"
  if [ -L "$f" ]; then
    ln -sf "$(readlink "$f")" "$ROOT/ocr/lib/$base"
    echo "lib $base -> $(readlink "$f")"
  else
    cp "$f" "$ROOT/ocr/lib/$base"
    chmod u+w "$ROOT/ocr/lib/$base"
    echo "lib $base $(stat -f%z "$ROOT/ocr/lib/$base") B"
  fi
done
# The dylib's install name decides what paddle_ocr looks for at
# runtime; assert it is @rpath-based (official ORT osx builds are).
install_name="$(otool -D "$ROOT/ocr/lib/libonnxruntime.${ORT_VERSION}.dylib" 2>/dev/null | tail -1 || true)"
echo "libonnxruntime install name: $install_name"
case "$install_name" in
  @rpath/*) ;;
  *) echo "::warning::unexpected ORT install name '$install_name'; rpath may not resolve" ;;
esac
# Ensure the symlink the install name points at exists.
case "$install_name" in
  @rpath/libonnxruntime.1.dylib)
    [ -e "$ROOT/ocr/lib/libonnxruntime.1.dylib" ] || \
      ln -sf libonnxruntime.${ORT_VERSION}.dylib "$ROOT/ocr/lib/libonnxruntime.1.dylib" ;;
esac

clang++ -O2 -std=c++17 \
  -arch arm64 -arch x86_64 -mmacosx-version-min=12.0 \
  -I"$ORT_ROOT/include" -I"$WORK" \
  "$ROOT/tools/ci/paddle_ocr.cpp" \
  -L"$ORT_ROOT/lib" -lonnxruntime \
  -Wl,-rpath,@executable_path/../lib \
  -o "$ROOT/ocr/bin/paddle_ocr"
chmod +x "$ROOT/ocr/bin/paddle_ocr"

archs="$(lipo -archs "$ROOT/ocr/bin/paddle_ocr")"
echo "paddle_ocr archs: $archs"
case "$archs" in *arm64*) ;; *) echo "missing arm64 slice"; exit 1;; esac
case "$archs" in *x86_64*) ;; *) echo "missing x86_64 slice"; exit 1;; esac
otool -L "$ROOT/ocr/bin/paddle_ocr"

codesign --force --sign - "$ROOT/ocr/lib/libonnxruntime.${ORT_VERSION}.dylib" || true
codesign --force --sign - "$ROOT/ocr/bin/paddle_ocr"
"$ROOT/ocr/bin/paddle_ocr" --version
find "$ROOT/ocr/paddle" -type f -exec ls -lh {} +
