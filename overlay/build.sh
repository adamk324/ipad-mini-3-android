#!/bin/bash
# Two resource overlays for LineageOS 19.1 (Android 12L), for /vendor/overlay. OUT is the folder for them.
set -euo pipefail
OUT=$(realpath -m "$1"); cd "$(dirname "$0")"; mkdir -p "$OUT"; T=$(mktemp -d)
B=$(ls -d "$ANDROID_HOME"/build-tools/* | sort -V | tail -n 1); J=$(ls -d "$ANDROID_HOME"/platforms/android-*/android.jar | sort -V | tail -n 1)
echo "$B $J"
keytool -genkeypair -keystore "$T/key" -storepass overlay -keypass overlay -alias o -keyalg RSA -keysize 2048 -validity 10000 -dname CN=overlay 2>/dev/null
for x in launcher systemui; do
  "$B/aapt2" compile --dir $x/res -o "$T/$x.zip"
  "$B/aapt2" link -I "$J" --manifest $x/AndroidManifest.xml --min-sdk-version 32 --target-sdk-version 32 --version-code 1 --version-name 1 --no-resource-deduping -o "$T/$x.apk" "$T/$x.zip"
  "$B/zipalign" -f 4 "$T/$x.apk" "$OUT/ipad-$x.apk"
  "$B/apksigner" sign --ks "$T/key" --ks-pass pass:overlay --min-sdk-version 32 "$OUT/ipad-$x.apk"
  "$B/apksigner" verify --min-sdk-version 32 "$OUT/ipad-$x.apk"
  "$B/aapt2" dump badging "$OUT/ipad-$x.apk" 2>/dev/null | head -n 3 || true
  "$B/aapt2" dump resources "$OUT/ipad-$x.apk"
  "$B/aapt2" dump xmltree --file AndroidManifest.xml "$OUT/ipad-$x.apk" | grep -E "overlay|targetPackage|isStatic|priority"
done
rm -r "$T"; rm -f "$OUT"/*.idsig; (cd "$OUT"; sha256sum *.apk > SHA256SUMS; ls -l)
