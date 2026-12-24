#!/usr/bin/env bash
# Compile la télécommande Android -> out/ALXamz-Telecommande.apk. Rien n'est installé sur le système.
# À lancer avant build_pc.sh : le PC propose cette application aux téléphones qui scannent le QR code.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; A="${DKP_CACHE:-$HOME/.cache/alxamz}/android"; mkdir -p "$A/dl"
G=https://dl.google.com/dl/android/maven2/com/android/tools
get() { [ -s "$A/dl/$1" ] || { echo "Téléchargement de $1"; curl -fsSL --retry 3 -o "$A/dl/$1.part" "$2"; mv "$A/dl/$1.part" "$A/dl/$1"; }; }
get jdk.tgz https://corretto.aws/downloads/latest/amazon-corretto-17-x64-linux-jdk.tar.gz
get android.jar https://repo1.maven.org/maven2/org/robolectric/android-all/14-robolectric-10818077/android-all-14-robolectric-10818077.jar
get aapt2.jar $G/build/aapt2/8.5.2-11315950/aapt2-8.5.2-11315950-linux.jar
get r8.jar $G/r8/8.5.35/r8-8.5.35.jar
get apksig.jar $G/build/apksig/8.5.2/apksig-8.5.2.jar
[ -x "$A/jdk/bin/java" ] || { mkdir -p "$A/jdk"; tar xzf "$A/dl/jdk.tgz" -C "$A/jdk" --strip-components=1; }
[ -x "$A/aapt2/aapt2" ] || { mkdir -p "$A/aapt2"; (cd "$A/aapt2" && "$A/jdk/bin/jar" xf ../dl/aapt2.jar); chmod +x "$A/aapt2/aapt2"; }
J="$A/jdk/bin"; M="$HERE/mobile"; W="$A/work"; rm -rf "$W"; mkdir -p "$W/gen" "$W/classes" "$HERE/out"
# La clé qui signe l'application : sans elle, une mise à jour ne s'installe pas par-dessus l'ancienne version. À garder, jamais à publier.
KEY="$M/signature.p12"
[ -f "$KEY" ] || { "$J/keytool" -genkeypair -keystore "$KEY" -storetype PKCS12 -storepass alxamz -alias alxamz -keyalg RSA -keysize 3072 -validity 12000 -dname "CN=ALXamz" 2>/dev/null; echo "Clé de signature créée : mobile/signature.p12 (à conserver)"; }
"$A/aapt2/aapt2" compile --dir "$M/res" -o "$W/res.zip"
"$A/aapt2/aapt2" link -I "$A/dl/android.jar" --manifest "$M/AndroidManifest.xml" --java "$W/gen" -o "$W/base.apk" "$W/res.zip"
"$J/javac" -encoding UTF-8 -source 8 -target 8 -nowarn -Xlint:-options -classpath "$A/dl/android.jar" -d "$W/classes" $(find "$M/java" "$W/gen" -name '*.java')
"$J/java" -cp "$A/dl/r8.jar" com.android.tools.r8.D8 --release --min-api 24 --lib "$A/dl/android.jar" --lib "$A/jdk" --output "$W" $(find "$W/classes" -name '*.class')
"$J/java" -cp "$A/dl/apksig.jar" "$HERE/tools/Paquet.java" "$W/base.apk" "$W/classes.dex" "$KEY" "$HERE/out/ALXamz-Telecommande.apk"
rm -f "$HERE"/out/*.idsig; echo "OK : out/ALXamz-Telecommande.apk"
