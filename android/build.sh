#!/usr/bin/env bash
# Builds the Android APK with Ubuntu packages only (no Android Studio or NDK):
#   clang lld openjdk-17-jdk-headless android-sdk-platform-23 aapt dalvik-exchange zipalign apksigner zip
# Signing: KEYSTORE=<file> KEYPASS=<password> (a new key is created if the file does not exist).
set -euo pipefail
: "${KEYSTORE:?}" "${KEYPASS:?}"
ROOT=$(cd "$(dirname "$0")/.." && pwd); cd "$ROOT"
JAR=${ANDROID_JAR:-/usr/lib/android-sdk/platforms/android-23/android.jar}
JDK=${JAVA_HOME:-$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")}
W=$(mktemp -d); mkdir -p "$W/classes" "$W/apk" dist
for pair in arm64-v8a:aarch64-linux-android24 x86_64:x86_64-linux-android24; do
  abi=${pair%:*}; mkdir -p "$W/apk/lib/$abi"
  clang --target=${pair#*:} -O2 -Wall -fPIC -shared -nostdlib -ffreestanding -fno-builtin -fno-stack-protector \
    -fuse-ld=lld -Wl,--no-undefined -Wl,-z,max-page-size=16384 -Wl,-soname,libfutureracer.so -s \
    -Iandroid/jni/stub -I"$JDK/include" -I"$JDK/include/linux" -Isrc \
    src/game.c src/soft.c android/jni/jni_bridge.c -o "$W/apk/lib/$abi/libfutureracer.so"
done
javac -nowarn -source 8 -target 8 -bootclasspath "$JAR" -d "$W/classes" android/java/com/andrebismara/futureracer/*.java
dalvik-exchange --dex --min-sdk-version=24 --output="$W/apk/classes.dex" "$W/classes"
aapt package -f -M android/AndroidManifest.xml -S android/res -I "$JAR" -F "$W/unaligned.apk"
(cd "$W/apk" && zip -q -r "$W/unaligned.apk" classes.dex lib)
zipalign -f -p 4 "$W/unaligned.apk" "$W/aligned.apk"
[ -f "$KEYSTORE" ] || keytool -genkeypair -keystore "$KEYSTORE" -storepass "$KEYPASS" -keypass "$KEYPASS" \
  -alias futureracer -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Future Racer"
apksigner sign --ks "$KEYSTORE" --ks-pass env:KEYPASS --key-pass env:KEYPASS \
  --out dist/FutureRacer-1.0.0.apk "$W/aligned.apk"
rm -f dist/FutureRacer-1.0.0.apk.idsig
apksigner verify --verbose dist/FutureRacer-1.0.0.apk
(cd dist && sha256sum FutureRacer-* > SHA256SUMS.txt)
