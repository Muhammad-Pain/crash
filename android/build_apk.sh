#!/usr/bin/env bash
# Сборка APK «Турбо Карт» без Gradle: NDK + CMake для кода игры, aapt2/d8/zipalign/apksigner для упаковки.
# Нужны ANDROID_SDK_ROOT (или ANDROID_HOME) и ANDROID_NDK (или ANDROID_NDK_HOME / ANDROID_NDK_LATEST_HOME).
# Использование: android/build_apk.sh [versionCode] [versionName]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SDK="${ANDROID_SDK_ROOT:-${ANDROID_HOME:?нужен ANDROID_SDK_ROOT}}"
NDK="${ANDROID_NDK_LATEST_HOME:-${ANDROID_NDK_HOME:-${ANDROID_NDK:?нужен ANDROID_NDK}}}"
VCODE="${1:-1}"
VNAME="${2:-1.0.$VCODE}"
ABIS="${ABIS:-arm64-v8a armeabi-v7a x86_64}"
MIN_API=24
# только выпущенные версии: предварительная платформа (beta) делает APK неустанавливаемым на обычных телефонах
BT="$SDK/build-tools/$(ls "$SDK/build-tools" | grep -E '^[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1)"
TARGET_API="$(ls "$SDK/platforms" | grep -E '^android-[0-9]+$' | sed 's/android-//' | awk '$1 <= 35' | sort -n | tail -1)"
PLAT="$SDK/platforms/android-$TARGET_API"
OUT="$ROOT/build-android"
echo "SDK build-tools: $BT"; echo "Платформа: $PLAT"; echo "NDK: $NDK"

rm -rf "$OUT/apk" "$OUT"/*.apk "$OUT/res.zip" "$OUT/classes"
mkdir -p "$OUT/apk/assets" "$OUT/classes"

# 1) код игры для каждой архитектуры процессора
for ABI in $ABIS; do
  B="$OUT/cmake-$ABI"
  cmake -S "$ROOT" -B "$B" -G "Unix Makefiles" \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$ABI" -DANDROID_PLATFORM="android-$MIN_API" \
    -DPLATFORM=Android -DOPENGL_VERSION="ES 3.0" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$B" --parallel
  mkdir -p "$OUT/apk/lib/$ABI"
  cp "$B/libmain.so" "$OUT/apk/lib/$ABI/libmain.so"
  "$NDK"/toolchains/llvm/prebuilt/*/bin/llvm-strip --strip-unneeded "$OUT/apk/lib/$ABI/libmain.so"
done

# 2) ресурсы игры: шрифт и т.п. (в APK лежат как assets/assets/...)
cp -r "$ROOT/assets" "$OUT/apk/assets/"

# 3) маленькая Java-обёртка (полный экран)
javac -source 8 -target 8 -nowarn -encoding UTF-8 -bootclasspath "$PLAT/android.jar" -classpath "$PLAT/android.jar" \
  -d "$OUT/classes" "$ROOT"/android/java/com/muhammadpain/turbokart/*.java
"$BT/d8" --release --min-api "$MIN_API" --lib "$PLAT/android.jar" --output "$OUT/apk" $(find "$OUT/classes" -name '*.class')

# 4) манифест, иконка, тема
"$BT/aapt2" compile --dir "$ROOT/android/res" -o "$OUT/res.zip"
"$BT/aapt2" link -o "$OUT/base.apk" -I "$PLAT/android.jar" --manifest "$ROOT/android/AndroidManifest.xml" \
  --min-sdk-version "$MIN_API" --target-sdk-version "$TARGET_API" \
  --version-code "$VCODE" --version-name "$VNAME" -A "$OUT/apk/assets" "$OUT/res.zip"
(cd "$OUT/apk" && zip -qr "$OUT/base.apk" classes.dex lib)

# 5) выравнивание и подпись
"$BT/zipalign" -p -f 4 "$OUT/base.apk" "$OUT/aligned.apk"
"$BT/apksigner" sign --ks "$ROOT/android/debug.keystore" --ks-pass pass:android --key-pass pass:android \
  --ks-key-alias androiddebugkey --out "$OUT/TurboKart.apk" "$OUT/aligned.apk"
"$BT/apksigner" verify --print-certs "$OUT/TurboKart.apk" | head -3
ls -la "$OUT/TurboKart.apk"
