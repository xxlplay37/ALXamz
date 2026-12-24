#!/usr/bin/env bash
# Outils et bibliothèques pour la version PC (Windows, et Linux pour les tests), dans le cache. Rien n'est installé sur le système.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; CACHE="${DKP_CACHE:-$HOME/.cache/alxamz}"; P="$CACHE/pc"; R="$CACHE/rootfs"
ZIG=0.17.1; SDL=2.30.10; JAN=2.14
export LD_LIBRARY_PATH="$R/usr/lib/x86_64-linux-gnu"
mkdir -p "$P/dl"; cd "$P"
get() { [ -s "dl/$1" ] || { echo "Téléchargement de $1"; curl -fsSL --retry 3 -o "dl/$1.part" "$2"; mv "dl/$1.part" "dl/$1"; }; }
get zig.tar.xz "https://ziglang.org/download/$ZIG/zig-x86_64-linux-$ZIG.tar.xz"
[ -x zig/zig ] || { mkdir -p zig; "$R/usr/bin/xz" -dc dl/zig.tar.xz | tar x -C zig --strip-components=1; }
get sdl-win.tgz "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL2-devel-$SDL-mingw.tar.gz"
[ -d sdl-win ] || { mkdir -p sdl-win; tar xzf dl/sdl-win.tgz -C sdl-win --strip-components=2 "SDL2-$SDL/x86_64-w64-mingw32"; }
CURLV="$(curl -fsSL https://curl.se/windows/ | grep -oE 'dl-[0-9._]+/curl-[0-9._]+-win64-mingw\.zip' | head -1 || true)"
if [ ! -d curl-win ]; then get curl-win.zip "https://curl.se/windows/$CURLV"; rm -rf cw; mkdir cw; "$R/usr/bin/unzip" -q dl/curl-win.zip -d cw; mv cw/* curl-win; rmdir cw; fi
get jansson.tgz "https://github.com/akheron/jansson/releases/download/v$JAN/jansson-$JAN.tar.gz"
[ -d jansson ] || { mkdir jansson; tar xzf dl/jansson.tgz -C jansson --strip-components=1; cp "$R/opt/devkitpro/portlibs/3ds/include/jansson_config.h" jansson/src/; }
[ -f jansson/src/jansson_private_config.h ] || printf "#define HAVE_STDINT_H 1\n#define HAVE_SYS_TYPES_H 1\n#define INITIAL_HASHTABLE_ORDER 3\n" > jansson/src/jansson_private_config.h
get sdl-src.tgz "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL2-$SDL.tar.gz"
if [ "${1:-}" = test ] && [ ! -f sdl-linux/lib/libSDL2.a ]; then  # SDL sans écran ni son, pour les tests automatiques
    rm -rf sdl-src sdl-build; mkdir sdl-src; tar xzf dl/sdl-src.tgz -C sdl-src --strip-components=1
    printf '#!/bin/sh\nexec "%s" cc "$@"\n' "$P/zig/zig" > zcc; printf '#!/bin/sh\nexec "%s" c++ "$@"\n' "$P/zig/zig" > zcxx; printf '#!/bin/sh\nexec "%s" ar "$@"\n' "$P/zig/zig" > zar; printf '#!/bin/sh\nexec "%s" ranlib "$@"\n' "$P/zig/zig" > zranlib; chmod +x zcc zcxx zar zranlib
    "$R/usr/bin/cmake" -S sdl-src -B sdl-build -G Ninja -DCMAKE_MAKE_PROGRAM="$R/usr/bin/ninja" -DCMAKE_C_COMPILER="$P/zcc" -DCMAKE_CXX_COMPILER="$P/zcxx" -DCMAKE_AR="$P/zar" -DCMAKE_RANLIB="$P/zranlib" -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF \
        -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_ALSA=OFF -DSDL_PULSEAUDIO=OFF -DSDL_OPENGL=OFF -DSDL_OPENGLES=OFF -DSDL_VULKAN=OFF -DSDL_UNIX_CONSOLE_BUILD=ON -DCMAKE_INSTALL_PREFIX="$P/sdl-linux" > sdl.log 2>&1 || { tail -20 sdl.log; exit 1; }
    "$R/usr/bin/cmake" --build sdl-build --target install >> sdl.log 2>&1 || { tail -20 sdl.log; exit 1; }
    rm -rf sdl-src sdl-build
fi
echo "OK : outils PC dans $P"
