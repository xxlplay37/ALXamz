#!/usr/bin/env bash
# Teste la partie réseau sur PC, sans compte Amazon (g++ et bibliothèques du cache de build.sh).
set -uo pipefail
cd "$(dirname "$0")"
R="${DKP_CACHE:-$HOME/.cache/alxamz}/rootfs"; T="$(mktemp -d)"; L="$R/usr/lib/x86_64-linux-gnu"
trap 'kill $M $P 2>/dev/null; rm -rf "$T"' EXIT; M=; P=
mkdir "$T/bin"; for x in as ld; do printf '#!/bin/sh\nexec "%s" "$@"\n' "$R/usr/bin/x86_64-linux-gnu-$x" > "$T/bin/$x"; done; chmod +x "$T/bin/"*
mkdir "$T/inc"; cp -r "$R"/opt/devkitpro/portlibs/3ds/include/{curl,jansson.h,jansson_config.h} "$T/inc/"
LD_LIBRARY_PATH="$L" "$R/usr/bin/x86_64-linux-gnu-g++-12" --sysroot="$R" -B"$T/bin" -std=gnu++17 -Wall -Wextra -g -DHOST_TEST -DDATA_DIR="\"$T/data\"" \
    -O1 -I"$T/inc" -I../source -I../source/micro test_main.cpp ../source/{amazon,avs,smart,recipe,feeds,lang,sync,music,ear,wakeword,net,util,log,weblink}.cpp ../source/micro/*.cpp -l:libcurl.so.4 -l:libjansson.so.4 -lpthread -Wl,--allow-shlib-undefined -o "$T/test" || exit 1
CHALLENGE_FILE="$T/challenge" perl mock_amazon.pl > "$T/mock.log" 2>&1 & M=$!
LD_LIBRARY_PATH="$L" "$T/test" & P=$!
W=http://127.0.0.1:8080; sleep 1
curl -s $W/ | grep -q "Ouvrir Amazon" && echo "ok     page" || echo "ECHEC page"
curl -s -d 'url=https://www.amazon.com/' $W/lien | grep -q "ne contient pas" && echo "ok     mauvaise adresse refusee" || echo "ECHEC mauvaise adresse"
curl -s -d 'cle=cle123' $W/cle | grep -q "Clé enregistrée" && echo "ok     cle" || echo "ECHEC cle"
loc="$(curl -s -o /dev/null -w '%{redirect_url}' $W/amazon)"
printf %s "$(sed 's/.*code_challenge=\([^&]*\).*/\1/' <<<"$loc")" > "$T/challenge"
curl -s --data-urlencode 'url=https://www.amazon.com/ap/maplanding?openid.mode=id_res&openid.oa2.authorization_code=ANcode%2B%2F%3D1&x=1' $W/lien | grep -q "C'est fait" && echo "ok     liaison" || { echo "ECHEC liaison"; kill $P; }
wait $P; rc=$?
echo "--- serveur"; cat "$T/mock.log"
grep -qE "Atnr|cle123|fr1" "$T/data/log.txt" && { echo "ECHEC secret dans le journal"; rc=1; } || echo "ok     aucun secret dans le journal"
grep -q ECHEC "$T/mock.log" && rc=1
[ $rc = 0 ] && echo "TOUT EST BON" || { echo "DES TESTS ECHOUENT"; cat "$T/data/log.txt"; }
exit $rc
