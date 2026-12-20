#!/bin/bash
# Uso: NDK=/caminho/android-ndk-r10e SDK=/caminho/android-sdk ./build.sh
set -e
: "${NDK:?defina NDK}"; : "${SDK:?defina SDK}"
BT=$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)
JAR="$SDK/platforms/android-10/android.jar"   # ou android-9

"$NDK/ndk-build" -j4

rm -rf out && mkdir -p out/lib/armeabi
cp libs/armeabi/libpockettest.so out/lib/armeabi/

"$BT/aapt" package -f -M AndroidManifest.xml -S res -I "$JAR" -F out/unsigned.apk
( cd out && "$BT/aapt" add unsigned.apk lib/armeabi/libpockettest.so )

[ -f debug.keystore ] || keytool -genkey -v -keystore debug.keystore -alias dbg \
  -keyalg RSA -keysize 2048 -validity 10000 -storepass android -keypass android -dname "CN=Debug"
jarsigner -sigalg SHA1withRSA -digestalg SHA1 -keystore debug.keystore \
  -storepass android -keypass android out/unsigned.apk dbg
"$BT/zipalign" -f 4 out/unsigned.apk out/PocketTest.apk

echo "OK: out/PocketTest.apk"
echo "Instalar: adb install -r out/PocketTest.apk"
echo "Logs:     adb logcat -s PocketTest"
echo "Verificar ARMv6: readelf -A libs/armeabi/libpockettest.so | grep -i 'Tag_CPU_arch'"
