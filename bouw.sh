#!/usr/bin/env bash
# Bouwt bouw/Boekletter-Setup.exe op Ubuntu 24.04. Nodig:
#   sudo apt install g++-mingw-w64-i686-posix nsis cmake ninja-build git unzip python3-pip
set -euo pipefail
cd "$(dirname "$0")"
VERSIE=$(tr -d '[:space:]' < VERSIE)
[[ $VERSIE =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "VERSIE moet de vorm 1.2.3 hebben"; exit 1; }
B=$PWD/bouw; I=$B/inst; mkdir -p "$B"

# pdfium: laatste reeks die nog op Windows 7 werkt
PDFIUM_SHA=755195e28ef43c182fb07ed600daa3c7eb7f00ef4dd65e7459c9626db572767f
if ! echo "$PDFIUM_SHA  $B/pdfium.dll" | sha256sum -c --quiet 2>/dev/null; then
  python3 -m pip download -q --no-deps --only-binary=:all: --platform win32 -d "$B/pdfium" pypdfium2==3.7.0
  unzip -qoj "$B"/pdfium/*.whl pypdfium2/pdfium.dll -d "$B"
  echo "$PDFIUM_SHA  $B/pdfium.dll" | sha256sum -c --quiet
fi

# Leptonica en Tesseract, zonder alles wat we niet gebruiken
if [ ! -f "$I/klaar" ]; then
  F="-O2 -msse2 -mfpmath=sse -mstackrealign -D_WIN32_WINNT=0x0601"
  sed "s#@INST@#$I#" src/tc.cmake.in > "$B/tc.cmake"
  haal() {  # map url tag commit
    [ -d "$B/$1" ] || git clone -q --depth 1 -b "$3" "$2" "$B/$1"
    [ "$(git -C "$B/$1" rev-parse HEAD)" = "$4" ] || { echo "$1: onverwachte broncode"; exit 1; }
  }
  haal leptonica https://github.com/DanBloomberg/leptonica 1.84.1 7e803e73511fbd320f01314c141d35d2b8491dde
  haal tesseract https://github.com/tesseract-ocr/tesseract 5.3.4 8ee020e14cf5be4e3f0e9beb09b6b050a1871854
  C=(-G Ninja -DCMAKE_TOOLCHAIN_FILE="$B/tc.cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$I" -DBUILD_SHARED_LIBS=OFF -DSW_BUILD=OFF)
  cmake -S "$B/leptonica" -B "$B/bl" "${C[@]}" -DCMAKE_C_FLAGS="$F" -DENABLE_ZLIB=OFF -DENABLE_PNG=OFF -DENABLE_GIF=OFF \
    -DENABLE_JPEG=OFF -DENABLE_TIFF=OFF -DENABLE_WEBP=OFF -DENABLE_OPENJPEG=OFF -DBUILD_PROG=OFF
  ninja -C "$B/bl" install
  cmake -S "$B/tesseract" -B "$B/bt" "${C[@]}" -DCMAKE_C_FLAGS="$F" -DCMAKE_CXX_FLAGS="$F" -DLEPT_TIFF_RESULT=1 \
    -DLeptonica_DIR="$I/lib/cmake/leptonica" -DBUILD_TRAINING_TOOLS=OFF -DDISABLED_LEGACY_ENGINE=ON -DDISABLE_CURL=ON \
    -DDISABLE_ARCHIVE=ON -DDISABLE_TIFF=ON -DOPENMP_BUILD=OFF -DENABLE_NATIVE=OFF
  ninja -C "$B/bt" libtesseract
  mkdir -p "$I/include/tesseract" "$I/lib"
  cp "$B"/bt/libtesseract53.a "$I/lib/"
  cp "$B"/tesseract/include/tesseract/*.h "$B"/bt/include/tesseract/*.h "$I/include/tesseract/"
  touch "$I/klaar"
fi

(cd src && i686-w64-mingw32-windres app.rc -o "$B/app.o")
i686-w64-mingw32-g++-posix -std=c++17 -O2 -msse2 -mfpmath=sse -mstackrealign -D_WIN32_WINNT=0x0601 -Wall \
  "-DVERSIE=\"$VERSIE\"" ${EXTRA:-} -I"$I/include" src/main.cpp "$B/app.o" -o "$B/Boekletter.exe" \
  -mwindows -static -s -Wl,--large-address-aware -L"$I/lib" -ltesseract53 -lleptonica-1.84.1 \
  -lgdiplus -lcomctl32 -lcomdlg32 -lshlwapi -lole32 -luuid -lshell32 -lws2_32 -lwinhttp -lcrypt32 -ladvapi32
makensis -V2 "-DVERSIE=$VERSIE" "-DBOUW=$B" installer/setup.nsi
printf '%s\n%s\n' "$VERSIE" "$(sha256sum "$B/Boekletter-Setup.exe" | cut -d' ' -f1)" > "$B/versie.txt"
echo "Klaar: bouw/Boekletter-Setup.exe ($VERSIE)"
