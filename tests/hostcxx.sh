#!/usr/bin/env bash
# g++ pour PC tiré du cache de build.sh. Usage : hostcxx.sh <arguments g++>
R="${DKP_CACHE:-$HOME/.cache/alxamz}/rootfs"; B="$(mktemp -d)"; trap 'rm -rf "$B"' EXIT
export LD_LIBRARY_PATH="$R/usr/lib/x86_64-linux-gnu"
for x in as ld; do printf '#!/bin/sh\nexec "%s" "$@"\n' "$R/usr/bin/x86_64-linux-gnu-$x" > "$B/$x"; chmod +x "$B/$x"; done
"$R/usr/bin/x86_64-linux-gnu-g++-12" --sysroot="$R" -B"$B" "$@"
