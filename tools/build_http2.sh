#!/usr/bin/env bash
# Compile nghttp2 et curl 8.4.0 (avec HTTP/2) pour 3DS dans le cache : le curl de devkitPro n'a pas HTTP/2.
# Mêmes options et même correctif que le paquet 3ds-curl de devkitPro. Appelé par build.sh si besoin.
set -euo pipefail
CACHE="${DKP_CACHE:-$HOME/.cache/alxamz}"
export DEVKITPRO="$CACHE/rootfs/opt/devkitpro"; export DEVKITARM="$DEVKITPRO/devkitARM"
OUT="$CACHE/http2"; TMP="$CACHE/http2-src"; PL="$DEVKITPRO/portlibs/3ds"
export PATH="$DEVKITARM/bin:$CACHE/rootfs/usr/bin:$PATH"
MAKE="$CACHE/rootfs/usr/bin/make"
rm -rf "$TMP" "$OUT"; mkdir -p "$TMP" "$OUT"; cd "$TMP"
curl -fsSLO https://github.com/nghttp2/nghttp2/releases/download/v1.64.0/nghttp2-1.64.0.tar.gz
curl -fsSLO https://curl.se/download/curl-8.4.0.tar.gz
curl -fsSLO https://raw.githubusercontent.com/devkitPro/pacman-packages/master/3ds/curl/curl-8.4.0.patch
sha256sum -c - <<'S'
20e73f3cf9db3f05988996ac8b3a99ed529f4565ca91a49eb0550498e10621e8  nghttp2-1.64.0.tar.gz
816e41809c043ff285e8c0f06a75a1fa250211bbfb2dc0a037eeef39f1a9e427  curl-8.4.0.tar.gz
e41d19d24631f3dce4a0e1c5f9fd92c36f4ddd803d07a943507dab525813ecbe  curl-8.4.0.patch
S
tar xzf nghttp2-1.64.0.tar.gz; tar xzf curl-8.4.0.tar.gz
F="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -O2 -mword-relocations -ffunction-sections -fdata-sections"
I="-D_3DS -D__3DS__ -I$OUT/include -I$PL/include -I$DEVKITPRO/libctru/include"
L="-L$OUT/lib -L$PL/lib -L$DEVKITPRO/libctru/lib"
( cd nghttp2-1.64.0
  ./configure --host=arm-none-eabi --prefix="$OUT" --enable-lib-only --disable-shared --enable-static CC=arm-none-eabi-gcc CFLAGS="$F" CPPFLAGS="$I" MAKE="$MAKE"
  "$MAKE" -C lib -j"$(nproc)"; "$MAKE" -C lib install ) > nghttp2.log 2>&1 || { tail -30 nghttp2.log; exit 1; }
( cd curl-8.4.0
  patch -Np1 -i ../curl-8.4.0.patch
  ./configure --host=arm-none-eabi --prefix="$OUT" --disable-shared --enable-static --disable-ipv6 --disable-unix-sockets \
    --disable-threaded-resolver --disable-manual --disable-pthreads --disable-socketpair --disable-ntlm-wb \
    --with-mbedtls="$PL" --with-nghttp2="$OUT" --without-ca-bundle --without-zstd --without-brotli --without-libidn2 --without-libpsl \
    CC=arm-none-eabi-gcc CFLAGS="$F" CPPFLAGS="$I" LDFLAGS="-specs=3dsx.specs $L" LIBS="-lctru" PKG_CONFIG=false MAKE="$MAKE"
  "$MAKE" -C lib -j"$(nproc)"; "$MAKE" -C lib install; "$MAKE" -C include install ) > curl.log 2>&1 || { tail -30 curl.log; exit 1; }
grep -q "define USE_NGHTTP2 1" curl-8.4.0/lib/curl_config.h
rm -rf "$TMP"; echo "OK : curl avec HTTP/2 dans $OUT"
