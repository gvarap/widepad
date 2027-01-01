#!/bin/sh
# Builds WidePad.exe. Needs only mingw-w64 (Linux: apt install g++-mingw-w64-x86-64, Windows: MSYS2 or w64devkit).
set -e
cd "$(dirname "$0")"
P=${PREFIX_TOOLS-x86_64-w64-mingw32-}
OUT=${1:-WidePad.exe}; if [ $# -gt 0 ]; then shift; fi
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
(cd src && "$P"windres -I. -o "$T/app.o" app.rc)
for f in src/*.cpp; do
  "$P"g++ -std=c++17 -O2 -Wall -Wextra -Wno-cast-function-type -Wno-missing-field-initializers -municode \
    -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000000 -ffunction-sections -fdata-sections -fno-rtti "$@" -c "$f" -o "$T/$(basename "$f").o" &
done
wait
"$P"g++ -municode -mwindows -static -s -Wl,--gc-sections,--dynamicbase,--nxcompat -o "$OUT" "$T"/*.o -lole32 -luuid -lwindowscodecs -lgdi32
ls -l "$OUT"
