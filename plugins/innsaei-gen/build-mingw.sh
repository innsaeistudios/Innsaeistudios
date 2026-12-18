#!/bin/sh
# Cross-compiles InnsaeiGen.dll on Linux with mingw-w64 (apt install g++-mingw-w64-x86-64).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/build-mingw}
mkdir -p "$OUT/deps" "$OUT/compat"
cd "$OUT/deps"
[ -d ffgl ] || git clone -q https://github.com/resolume/ffgl.git && git -C ffgl checkout -q 5b6e07840277df9ec35a228b9eb067636316350f
[ -d glew-2.1.0 ] || curl -sSL https://github.com/nigels-com/glew/releases/download/glew-2.1.0/glew-2.1.0.tgz | tar xz
echo '#include <windows.h>' > "$OUT/compat/Windows.h"   # FFGL includes <Windows.h>; Linux is case-sensitive
cd "$OUT"
x86_64-w64-mingw32-gcc-posix -O2 -DGLEW_STATIC -Ideps/glew-2.1.0/include -c deps/glew-2.1.0/src/glew.c -o glew.o
x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -DGLEW_STATIC -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 \
  -Icompat -Ideps/glew-2.1.0/include -Ideps/ffgl/source/lib -Wno-attributes \
  -shared -o InnsaeiGen.dll \
  "$HERE"/src/InnsaeiGen.cpp "$HERE"/src/Models.cpp "$HERE"/src/Util.cpp "$HERE"/src/Config.cpp "$HERE"/src/Conform.cpp \
  "$HERE"/src/HapCache.cpp "$HERE"/src/Job.cpp "$HERE"/src/PlatformWin.cpp deps/ffgl/source/lib/FFGLSDK.cpp glew.o \
  -static -static-libgcc -static-libstdc++ -lwinhttp -lcrypt32 -lole32 -lshell32 -lopengl32 -luuid
x86_64-w64-mingw32-strip InnsaeiGen.dll
echo "built $OUT/InnsaeiGen.dll"
