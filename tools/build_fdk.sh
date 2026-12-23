#!/usr/bin/env bash
# Compile le décodeur AAC (fdk-aac 2.0.3, partie décodage) dans le cache. Usage : build_fdk.sh [3ds|pc]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; CACHE="${DKP_CACHE:-$HOME/.cache/alxamz}"; WHAT="${1:-3ds}"
SRC="$CACHE/fdk-src"; OUT="$CACHE/fdk-$WHAT"
if [ ! -d "$SRC/fdk-aac-2.0.3" ]; then
    mkdir -p "$SRC"; curl -fsSL -o "$SRC/fdk.tgz" https://codeload.github.com/mstorsjo/fdk-aac/tar.gz/refs/tags/v2.0.3; tar xzf "$SRC/fdk.tgz" -C "$SRC"
fi
cd "$SRC/fdk-aac-2.0.3"; rm -rf "$OUT"; mkdir -p "$OUT/obj" "$OUT/lib" "$OUT/include/fdk-aac"
L="libAACdec libFDK libMpegTPDec libPCMutils libSACdec libSBRdec libSYS libArithCoding libDRCdec"
I=""; for l in $L; do I="$I -I$l/include"; done
if [ "$WHAT" = 3ds ]; then
    B="$CACHE/rootfs/opt/devkitpro/devkitARM/bin/arm-none-eabi-"; CXX=("${B}g++" -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -mword-relocations); AR="${B}ar"
else
    CXX=(bash "$HERE/../tests/hostcxx.sh"); AR="$CACHE/rootfs/usr/bin/x86_64-linux-gnu-ar"; export LD_LIBRARY_PATH="$CACHE/rootfs/usr/lib/x86_64-linux-gnu"
fi
N=0
for l in $L; do for f in "$l"/src/*.cpp; do
    "${CXX[@]}" -O2 -w -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections $I -c "$f" -o "$OUT/obj/$(basename "$f" .cpp).o" & N=$((N + 1)); [ $((N % $(nproc))) = 0 ] && wait
done; done; wait
"$AR" rcs "$OUT/lib/libfdk-aac.a" "$OUT"/obj/*.o; rm -rf "$OUT/obj"
cp libAACdec/include/aacdecoder_lib.h libSYS/include/{FDK_audio.h,machine_type.h,genericStds.h,syslib_channelMapDescr.h} "$OUT/include/fdk-aac/" 2>/dev/null || cp libSYS/include/*.h libAACdec/include/*.h "$OUT/include/fdk-aac/"
echo "OK : $OUT ($N fichiers)"
