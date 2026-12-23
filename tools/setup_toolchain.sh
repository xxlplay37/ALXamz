#!/usr/bin/env bash
# Télécharge devkitARM (libctru, citro2d, tex3ds, make...) sans rien installer sur le système.
# Source : l'image Docker officielle devkitpro/devkitarm, téléchargée couche par couche
# avec l'API du registre Docker (docker n'est pas nécessaire).
# Résultat : $CACHE/rootfs/opt/devkitpro (+ les outils Linux de l'image, dont make).
set -euo pipefail

CACHE="${DKP_CACHE:-$HOME/.cache/alxamz}"
IMAGE="devkitpro/devkitarm"
TAG="${DKP_TAG:-latest}"
ROOT="$CACHE/rootfs"

# --- makerom + bannertool (pour le .cia) ---
# makerom 0.18.4 : la 0.19 demande glibc 2.38 (le conteneur Debian 12 a la 2.36).
# bannertool : le dépôt d'origine (Steveice10) a disparu, on prend la copie de diasurgical.
TOOLS="$CACHE/tools"
fetch_tool() {  # nom url chemin_dans_le_zip
    [ -x "$TOOLS/$1" ] && return 0
    mkdir -p "$TOOLS/dl"
    echo "Téléchargement de $1..."
    curl -fsSL --retry 3 -o "$TOOLS/dl/$1.zip" "$2"
    perl -MIO::Uncompress::Unzip=unzip,\$UnzipError \
        -e 'unzip $ARGV[0] => $ARGV[1], Name => $ARGV[2] or die $UnzipError' \
        "$TOOLS/dl/$1.zip" "$TOOLS/$1" "$3"
    chmod +x "$TOOLS/$1"
}
fetch_tool makerom \
    https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.18.4/makerom-v0.18.4-ubuntu_x86_64.zip \
    makerom
fetch_tool bannertool \
    https://github.com/diasurgical/bannertool/releases/download/1.2.0/bannertool.zip \
    linux-x86_64/bannertool

if [ -x "$ROOT/opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc" ]; then
    echo "devkitARM déjà présent dans $ROOT"
    exit 0
fi

mkdir -p "$CACHE/layers" "$ROOT"
cd "$CACHE"

token() {
    curl -fsSL "https://auth.docker.io/token?service=registry.docker.io&scope=repository:$IMAGE:pull" \
        | perl -ne 'print $1 if /"token"\s*:\s*"([^"]+)"/'
}
TOK="$(token)"
REG="https://registry-1.docker.io/v2/$IMAGE"
ACCEPT='application/vnd.oci.image.index.v1+json,application/vnd.docker.distribution.manifest.list.v2+json,application/vnd.oci.image.manifest.v1+json,application/vnd.docker.distribution.manifest.v2+json'

echo "Lecture du manifeste $IMAGE:$TAG..."
curl -fsSL -H "Authorization: Bearer $TOK" -H "Accept: $ACCEPT" "$REG/manifests/$TAG" > manifest.json

# Index multi-architecture -> choisir linux/amd64
if grep -q '"manifests"' manifest.json; then
    DIGEST="$(perl -0ne 'while (/\{[^{}]*?"digest"\s*:\s*"([^"]+)"[^{}]*?"platform"\s*:\s*\{[^{}]*?"architecture"\s*:\s*"amd64"/gs) { print $1; last }' manifest.json)"
    [ -n "$DIGEST" ] || { echo "Pas de manifeste amd64"; exit 1; }
    curl -fsSL -H "Authorization: Bearer $TOK" -H "Accept: $ACCEPT" "$REG/manifests/$DIGEST" > manifest.json
fi

LAYERS="$(perl -0ne 'if (/"layers"\s*:\s*\[(.*)\]/s) { my $l=$1; print "$1\n" while $l =~ /"digest"\s*:\s*"(sha256:[0-9a-f]+)"/g }' manifest.json)"
[ -n "$LAYERS" ] || { echo "Aucune couche trouvée"; exit 1; }

for d in $LAYERS; do
    f="layers/${d#sha256:}.tar.gz"
    if [ ! -s "$f" ]; then
        echo "Téléchargement de la couche $d..."
        TOK="$(token)"
        curl -fSL --retry 3 -H "Authorization: Bearer $TOK" "$REG/blobs/$d" -o "$f.part"
        mv "$f.part" "$f"
    fi
    echo "Extraction de $d..."
    # Couches Docker : on ignore les fichiers spéciaux (périphériques) et les whiteouts.
    tar -xzf "$f" -C "$ROOT" --no-same-owner --no-same-permissions --exclude='dev/*' \
        --exclude='*.wh.*' 2>/dev/null || true
done

if [ -x "$ROOT/opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc" ]; then
    echo "OK : devkitARM installé dans $ROOT/opt/devkitpro"
else
    echo "Échec : arm-none-eabi-gcc introuvable après extraction"
    exit 1
fi
