#!/usr/bin/env bash
# Puts the built libraries, the Java classes, the launcher's page and the certificates into a signed APK, with the SDK's own tools (no Gradle).
#   android/build_apk.sh <cmake build dir> <launcher ui html> <out.apk> <version name> <version code>
# ANDROID_ABI: what the libraries were built for (arm64-v8a when not said).
# The signing key: ANDROID_KEYSTORE (a PKCS12 file, password in ANDROID_KEYSTORE_PASSWORD, alias "falcon"), else a new one for this build, which a phone
# will not install over an app signed with another (uninstall that first).
set -euo pipefail

build=$1
page=$2
out=$3
version=$4
code=$5
here=$(cd "$(dirname "$0")" && pwd)
tools="$ANDROID_HOME/build-tools/$(ls "$ANDROID_HOME/build-tools" | sort -V | tail -1)"
jar="$ANDROID_HOME/platforms/android-34/android.jar"
work=$(mktemp -d)
abi=${ANDROID_ABI:-arm64-v8a}

mkdir -p "$work/res/drawable-nodpi" "$work/assets" "$work/classes" "$work/dex" "$work/lib/$abi"
cp "$here/../resources/falcon_icon.png" "$work/res/drawable-nodpi/icon.png"
cp "$page" "$work/assets/launcher.html"
cp "$here/../certs/cacert.pem" "$work/assets/cacert.pem"
for library in libfalcon_game.so libfalcon_launcher.so; do
    found=$(find "$build" -name "$library" | head -1)
    [ -n "$found" ] || { echo "$library was not built"; exit 1; }
    "$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" --strip-unneeded -o "$work/lib/$abi/$library" "$found"
done

"$tools/aapt2" compile --dir "$work/res" -o "$work/res.zip"
"$tools/aapt2" link -o "$work/app.apk" -I "$jar" --manifest "$here/AndroidManifest.xml" --min-sdk-version 26 --target-sdk-version 34 \
    --version-name "$version" --version-code "$code" -A "$work/assets" "$work/res.zip"
javac -encoding utf-8 -source 11 -target 11 -classpath "$jar" -d "$work/classes" $(find "$here/java" -name '*.java')
"$tools/d8" --release --min-api 26 --lib "$jar" --output "$work/dex" $(find "$work/classes" -name '*.class')
(cd "$work/dex" && zip -q "$work/app.apk" classes.dex)
(cd "$work" && zip -q -r app.apk lib)
"$tools/zipalign" -f -p 4 "$work/app.apk" "$work/aligned.apk"

if [ -z "${ANDROID_KEYSTORE:-}" ]; then
    ANDROID_KEYSTORE="$work/key.p12"
    export ANDROID_KEYSTORE_PASSWORD=falcon-throwaway
    keytool -genkeypair -keystore "$ANDROID_KEYSTORE" -storetype PKCS12 -storepass "$ANDROID_KEYSTORE_PASSWORD" -keypass "$ANDROID_KEYSTORE_PASSWORD" \
        -alias falcon -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Falcon test build"
fi
"$tools/apksigner" sign --ks "$ANDROID_KEYSTORE" --ks-key-alias falcon --ks-pass env:ANDROID_KEYSTORE_PASSWORD --out "$out" "$work/aligned.apk"
"$tools/apksigner" verify "$out"
rm -rf "$work"
ls -l "$out"
