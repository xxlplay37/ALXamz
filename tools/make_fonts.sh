#!/usr/bin/env bash
# Crée les polices à leur taille exacte d'affichage (aucune réduction à l'écran = texte net). Tailles en points (1 pt = 1,333 px).
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; M="${DKP_CACHE:-$HOME/.cache/alxamz}/rootfs/opt/devkitpro/tools/bin/mkbcfnt"
F="$HERE/assets/fonts"; O="$HERE/romfs/fonts"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; mkdir -p "$O"
echo "0x20 0x25 0x2B 0x2C 0x2D 0x2E 0x30 0x31 0x32 0x33 0x34 0x35 0x36 0x37 0x38 0x39 0x3A 0x3F 0x43 0x46 0x68 0x6D 0x73 0xB0" > "$T/chiffres"
# Icônes utilisées dans source/ui.cpp (enum Ico)
echo "0xe145 0xe855 0xef44 0xe0b7 0xe5ca 0xe5cc 0xe5cb 0xe5cd 0xe2bd 0xe872 0xe1b8 0xe88a 0xe312 0xe029 0xe405 0xe034 0xe037 0xe03e 0xe5d5 0xe15b 0xe8b8 0xe044 0xe045 0xe32d 0xe047 0xe425 0xe430 0xe2c7 0xe157 0xe050 0xe40a 0xe9ba 0xe518 0xe5d3 0xe91c 0xe333" > "$T/icones"
"$M" -s 8  -o "$O/small.bcfnt" "$F/Nunito-Bold.ttf"
"$M" -s 10 -o "$O/body.bcfnt"  "$F/Nunito-SemiBold.ttf"
"$M" -s 13 -o "$O/title.bcfnt" "$F/Nunito-Bold.ttf"
"$M" -s 24 -w "$T/chiffres" -o "$O/big.bcfnt"   "$F/Nunito-Bold.ttf"
"$M" -s 52 -w "$T/chiffres" -o "$O/clock.bcfnt" "$F/Nunito-Bold.ttf"
"$M" -s 15 -w "$T/icones" -o "$O/ico20.bcfnt" "$F/MaterialIconsRound.otf"
"$M" -s 27 -w "$T/icones" -o "$O/ico36.bcfnt" "$F/MaterialIconsRound.otf"
"$M" -s 54 -w "$T/icones" -o "$O/ico72.bcfnt" "$F/MaterialIconsRound.otf"
