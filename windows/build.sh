#!/bin/bash
# Builds the plugin, the tests and the installer on Windows. Run it in Git Bash.
# Needs LLVM, Visual Studio's build tools, vcpkg and Inno Setup.
# GitHub does this for us: see .github/workflows/build.yml.
set -euo pipefail
cd "$(dirname "$0")/.."

# The lists live in the Makefile, so there is only one place to change them.
from_makefile() { sed -e ':a' -e '/\\$/{N;s/\\\n//;ba' -e '}' Makefile | sed -n "s/^$1 = //p" | head -1; }
VERSION=$(from_makefile VERSION)
OBS_VERSION=$(from_makefile OBS_VERSION)
SOURCES=$(from_makefile SOURCES)
LIBRARIES=$(from_makefile LIBRARIES)
OBS_SHA256=18a68c325adbda6f6082d5281021a8d1e35a6432842800618e8690b71925c107

OBS=build/windows/obs # the real OBS, to link against and to test with
CURL=${VCPKG_INSTALLATION_ROOT//\\//}/installed/x64-windows-static-md
mkdir -p build/windows

if [ ! -d vendor/obs-studio ]; then
  git -c advice.detachedHead=false clone -q --depth 1 --branch "$OBS_VERSION" --filter=blob:none --sparse \
    https://github.com/obsproject/obs-studio.git vendor/obs-studio
  git -C vendor/obs-studio sparse-checkout set libobs deps/w32-pthreads
fi
if [ ! -d $OBS ]; then
  curl -fsSL -o build/windows/obs.zip "https://github.com/obsproject/obs-studio/releases/download/$OBS_VERSION/OBS-Studio-$OBS_VERSION-Windows-x64.zip"
  echo "$OBS_SHA256 build/windows/obs.zip" | sha256sum -c
  mkdir -p $OBS
  /c/Windows/System32/tar.exe -xf build/windows/obs.zip -C $OBS # it knows zip too
  rm build/windows/obs.zip
fi

# On Windows you link against a .lib file, a list of what is in the .dll. OBS
# doesn't ship them, so we make them from the .dll files.
for name in obs w32-pthreads; do
  { echo "LIBRARY $name.dll"; echo EXPORTS
    llvm-readobj --coff-exports $OBS/bin/64bit/$name.dll | tr -d '\r' | sed -n 's/^ *Name: \(..*\)/  \1/p'; } > build/windows/$name.def
  llvm-lib -nologo -machine:x64 -def:build/windows/$name.def -out:build/windows/$name.lib
done

# curl goes inside our .dll. The C library doesn't: we share OBS's, because a
# FILE or memory from one copy of it can't be used by another.
FLAGS="-std=gnu17 -Wall -Wextra -O2 -fms-runtime-lib=dll -D_CRT_SECURE_NO_WARNINGS -DCURL_STATICLIB
  -isystem vendor/obs-studio/libobs -isystem vendor/obs-studio/deps/w32-pthreads -isystem vendor/include
  -isystem vendor/nanopb -isystem generated -isystem vendor/cjson -isystem $CURL/include"
# From vcpkg: curl, and zlib, which curl uses.
LIBS="-Lbuild/windows -lobs -lw32-pthreads $(echo $CURL/lib/*.lib) -lws2_32 -lcrypt32 -lbcrypt -lsecur32 -ladvapi32 -liphlpapi
  -Wl,-nodefaultlib:libcmt -Wl,-defaultlib:msvcrt"

clang $FLAGS -UNDEBUG -Wno-deprecated-declarations tests.c seating.c frame.c action.c counter.c feed.c \
  link.c decode.c $LIBRARIES -o build/windows/tests.exe $LIBS
PATH="$PWD/$OBS/bin/64bit:$PATH" build/windows/tests.exe

PLUGIN=build/windows/raw-poker
rm -rf $PLUGIN && mkdir -p $PLUGIN/bin/64bit $PLUGIN/data
clang $FLAGS -g -shared $SOURCES $LIBRARIES -o $PLUGIN/bin/64bit/raw-poker.dll $LIBS
rm -f $PLUGIN/bin/64bit/*.lib $PLUGIN/bin/64bit/*.exp
mkdir -p build/windows/raw-poker-symbols && mv $PLUGIN/bin/64bit/*.pdb build/windows/raw-poker-symbols/ # for reading crashes
cp -R samples licenses icons shapes.effect $PLUGIN/data/
for name in curl zlib; do cp "$CURL/share/$name/copyright" $PLUGIN/data/licenses/$name.txt; done
echo "It needs:"; llvm-readobj --coff-imports $PLUGIN/bin/64bit/raw-poker.dll | sed -n 's/^  Name: /  /p'

MSYS2_ARG_CONV_EXCL='*' "/c/Program Files (x86)/Inno Setup 6/ISCC.exe" /Q "/DVersion=$VERSION" 'windows\installer.iss'
ls -l build/*.exe
