#!/usr/bin/env bash
# Compile la version PC. ./build_pc.sh : Windows -> out/ALXamz-PC/ et .zip ; ./build_pc.sh test DOSSIER : Linux sans écran, pour les tests.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; CACHE="${DKP_CACHE:-$HOME/.cache/alxamz}"; P="$CACHE/pc"; MODE="${1:-win}"
[ -x "$CACHE/rootfs/usr/bin/xz" ] || bash "$HERE/tools/setup_toolchain.sh"
bash "$HERE/tools/setup_pc.sh" "$([ "$MODE" = test ] && echo test || true)" >/dev/null
for h in stb_truetype stb_image_write; do [ -s "$P/dl/$h.h" ] || curl -fsSL -o "$P/dl/$h.h" "https://raw.githubusercontent.com/nothings/stb/master/$h.h"; done
FDKSRC="$CACHE/fdk-src/fdk-aac-2.0.3"; [ -d "$FDKSRC" ] || bash "$HERE/tools/build_fdk.sh" 3ds >/dev/null
OBJ="$P/obj-$MODE"; mkdir -p "$OBJ"
if [ "$MODE" = test ]; then TGT=(-target x86_64-linux-gnu.2.31); else TGT=(-target x86_64-windows-gnu); fi
ZCC="$P/zig/zig cc"; ZCXX="$P/zig/zig c++"
DEF=(-DPC_APP -D"BUILD_STAMP=\"$(date +%Y-%m-%d_%H:%M)\"" -DCURL_NO_OLDIES); INC=(-I"$HERE/pc" -I"$HERE/pc/compat" -I"$HERE/source" -I"$HERE/source/micro" -I"$P/dl" -I"$P/jansson/src" -I"$P/fdk-inc")
mkdir -p "$P/fdk-inc/fdk-aac"; cp -u "$FDKSRC"/libAACdec/include/*.h "$FDKSRC"/libSYS/include/*.h "$P/fdk-inc/fdk-aac/"
[ "$MODE" != wintest ] || DEF+=(-DHOST_TEST)
if [ "$MODE" = test ]; then DEF+=(-DHOST_TEST); INC+=(-I"$P/sdl-linux/include/SDL2" -I"$CACHE/rootfs/opt/devkitpro/portlibs/3ds/include/curl/.." )
    mkdir -p "$P/curl-inc"; cp -ru "$CACHE/rootfs/opt/devkitpro/portlibs/3ds/include/curl" "$P/curl-inc/"; INC=("${INC[@]:0:${#INC[@]}-1}" -I"$P/curl-inc")
else DEF+=(-DWIN32_LEAN_AND_MEAN -DNOMINMAX -D_POSIX_THREAD_SAFE_FUNCTIONS -include "$HERE/pc/compat/windows_pre.h"); INC+=(-I"$P/sdl-win/include/SDL2" -I"$P/curl-win/include"); fi
J=0; FAIL="$OBJ/echec"; rm -f "$FAIL" "$OBJ"/app_* "$OBJ"/pc_*
cc() { # objet, source, options...
    local o="$OBJ/$1.o" src="$2"; shift 2
    [ -f "$o" ] && [ "$o" -nt "$src" ] && [ "${CLEANOBJ:-}" != 1 ] && [[ "$o" == *lib_* ]] && return 0
    { "$@" -c "$src" -o "$o" || touch "$FAIL"; } & J=$((J + 1)); [ $((J % $(nproc))) = 0 ] && wait || true
}
FI=(); for l in libAACdec libFDK libMpegTPDec libPCMutils libSACdec libSBRdec libSYS libArithCoding libDRCdec; do FI+=(-I"$FDKSRC/$l/include"); done
for l in libAACdec libFDK libMpegTPDec libPCMutils libSACdec libSBRdec libSYS libArithCoding libDRCdec; do for f in "$FDKSRC/$l"/src/*.cpp; do cc "lib_fdk_$(basename "$f" .cpp)" "$f" $ZCXX "${TGT[@]}" -O2 -w -fno-exceptions -fno-rtti -fno-sanitize=undefined "${FI[@]}"; done; done
for f in "$P"/jansson/src/*.c; do cc "lib_json_$(basename "$f" .c)" "$f" $ZCC "${TGT[@]}" -O2 -w -DHAVE_STDINT_H -I"$P/jansson/src"; done
wait
FLAGS=(-std=gnu++17 -O2 -Wall -Wno-unused-function -Wno-c23-extensions -Wno-deprecated-declarations -fno-sanitize=undefined)
for f in "$HERE"/source/*.cpp; do n="$(basename "$f" .cpp)"; case "$n" in gfx_3ds|platform_3ds|audio|mic|ui) continue;; esac
    M=(); [ "$n" = main ] && M=(-Dmain=app_main); cc "app_$n" "$f" $ZCXX "${TGT[@]}" "${FLAGS[@]}" "${DEF[@]}" "${INC[@]}" "${M[@]}"; done
for f in "$HERE"/pc/*.cpp; do cc "pc_$(basename "$f" .cpp)" "$f" $ZCXX "${TGT[@]}" "${FLAGS[@]}" "${DEF[@]}" "${INC[@]}"; done
for f in "$HERE"/source/micro/*.cpp; do cc "lib_micro_$(basename "$f" .cpp)" "$f" $ZCXX "${TGT[@]}" -O2 -w -fno-sanitize=undefined -I"$HERE/source/micro"; done
cc lib_qr "$HERE/source/qrcodegen.c" $ZCC "${TGT[@]}" -O2 -w; wait
[ ! -e "$FAIL" ] || { echo "Échec de la compilation"; exit 1; }
if [ "$MODE" = test ]; then
    $ZCXX "${TGT[@]}" "$OBJ"/*.o "$P/sdl-linux/lib/libSDL2.a" -L"$CACHE/rootfs/usr/lib/x86_64-linux-gnu" -l:libcurl.so.4 -lpthread -ldl -lm -Wl,--allow-shlib-undefined -o "${2:?dossier}/alxamz-test"
    echo "OK : ${2}/alxamz-test"
else
    D="$P/paquet/ALXamz-PC"; [ "$MODE" != wintest ] || D="${2:?dossier}"; mkdir -p "$D"
    (cd "$HERE/pc" && "$P/zig/zig" rc /:auto-includes gnu /fo "$OBJ/app.res" app.rc)
    $ZCXX "${TGT[@]}" -O2 -s -Wl,--subsystem,windows "$OBJ"/*.o "$OBJ/app.res" "$P/sdl-win/lib/libSDL2.dll.a" "$P/curl-win/lib/libcurl.dll.a" -lws2_32 -liphlpapi -ladvapi32 -lshell32 -lole32 -luser32 -o "$D/ALXamz.exe"
    cp "$P/sdl-win/bin/SDL2.dll" "$P/curl-win/bin/libcurl-x64.dll" "$D/"; cp "$HERE/LICENSE" "$HERE/CREDITS.md" "$D/"; cp -r "$HERE/licenses" "$D/"; rm -f "$D"/*.pdb
    [ -f "$HERE/pc/LISEZMOI.txt" ] && cp "$HERE/pc/LISEZMOI.txt" "$D/"
    [ "$MODE" != wintest ] || exit 0
    mkdir -p "$HERE/out/ALXamz-PC"; rm -f "$P/paquet/ALXamz-PC.zip"; (cd "$P/paquet" && perl -MIO::Compress::Zip=:all -MFile::Find -e 'my @f; find({no_chdir => 1, wanted => sub { push @f, $_ if -f }}, "ALXamz-PC"); zip [sort @f] => "ALXamz-PC.zip" or die $ZipError')
    cp "$P/paquet/ALXamz-PC.zip" "$HERE/out/"; echo "OK : out/ALXamz-PC.zip"
    cp -r "$D"/. "$HERE/out/ALXamz-PC/" 2>/dev/null && echo "OK : out/ALXamz-PC/ALXamz.exe" || echo "out/ALXamz-PC n'est pas à jour : ferme ALXamz, puis relance ce script."
fi
