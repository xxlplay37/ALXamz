#!/usr/bin/env bash
# Compile Alexa 3DS -> out/alexa3ds.3dsx + out/alexa3ds.cia   (./build.sh clean : tout effacer)
# Utilise les outils du cache commun et compile hors de /mnt/c (make ne gère pas les espaces).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
CACHE="${DKP_CACHE:-$HOME/.cache/alxamz}"
ROOT="$CACHE/rootfs"; TOOLS="$CACHE/tools"; WORK="$CACHE/work-alexa"
if [ "${1:-}" = clean ]; then rm -rf "$WORK"; echo "Nettoyé."; exit 0; fi
if [ ! -x "$ROOT/opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc" ] || [ ! -x "$TOOLS/makerom" ]; then
    bash "$HERE/tools/setup_toolchain.sh"
fi
export HTTP2_DIR="$CACHE/http2"   # curl avec HTTP/2
export FDK_DIR="$CACHE/fdk-3ds"     # décodeur AAC
[ -f "$FDK_DIR/lib/libfdk-aac.a" ] || bash "$HERE/tools/build_fdk.sh" 3ds
[ -f "$HERE/romfs/fonts/ico72.bcfnt" ] || bash "$HERE/tools/make_fonts.sh"
[ -f "$HTTP2_DIR/lib/libcurl.a" ] || bash "$HERE/tools/build_http2.sh"
export DEVKITPRO="$ROOT/opt/devkitpro"
export DEVKITARM="$DEVKITPRO/devkitARM"
export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH"
mkdir -p "$WORK" "$HERE/out"
rm -rf "$WORK/source" "$WORK/romfs"
cp -rp "$HERE/source" "$HERE/romfs" "$HERE/Makefile" "$WORK/"
cp "$HERE/assets/icon.png" "$WORK/icon.png"
rm -f "$WORK/build/main.o"
"$ROOT/usr/bin/make" -C "$WORK" -j"$(nproc)"
cp "$WORK/alexa3ds.3dsx" "$HERE/out/"
cd "$WORK"
"$TOOLS/bannertool" makebanner -i "$HERE/assets/banner.png" -a "$HERE/assets/banner.wav" -o banner.bnr >/dev/null
"$TOOLS/bannertool" makesmdh -s "Alexa 3DS" -l "Client Alexa non officiel" -p "ALXamz" -i "$HERE/assets/icon.png" -o icon.smdh >/dev/null
"$TOOLS/makerom" -f cia -o alexa3ds.cia -elf alexa3ds.elf -rsf "$HERE/app.rsf" -target t -exefslogo -icon icon.smdh -banner banner.bnr \
    -DAPP_TITLE="Alexa 3DS" -DAPP_PRODUCT_CODE=CTR-P-ALX3 -DAPP_UNIQUE_ID=0xF7A3E -DAPP_ROMFS=romfs
cp alexa3ds.cia "$HERE/out/"
echo "OK : out/alexa3ds.cia et .3dsx"
