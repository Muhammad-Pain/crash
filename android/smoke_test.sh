#!/usr/bin/env bash
# Быстрая проверка APK на эмуляторе Android (GitHub Actions): ставит игру, запускает,
# нажимает «Старт», ставит на паузу и снимает экран на каждом шаге.
set -x
APK="${1:-build-android/TurboKart.apk}"
OUT="${2:-smoke}"
PKG=com.muhammadpain.turbokart
mkdir -p "$OUT"
adb install -r "$APK" || exit 1
adb logcat -c
adb shell am start -W -n "$PKG/.MainActivity"
sleep 40
adb exec-out screencap -p > "$OUT/1_menu.png"
read W H < <(python3 -c "import struct,sys;d=open('$OUT/1_menu.png','rb').read(24);w,h=struct.unpack('>II',d[16:24]);print(max(w,h),min(w,h))")
echo "screen ${W}x${H}"
# кнопка «СТАРТ»: по центру, 80 единиц интерфейса от низа (интерфейс высотой 720)
adb shell input tap $((W/2)) $((H - H*80/720))
sleep 25
adb exec-out screencap -p > "$OUT/2_race.png"
# «назад» = пауза
adb shell input keyevent KEYCODE_BACK
sleep 6
adb exec-out screencap -p > "$OUT/3_pause.png"
adb logcat -d -s raylib:V AndroidRuntime:E DEBUG:V libc:F > "$OUT/logcat.txt"
if adb shell pidof "$PKG"; then
  echo "ИГРА РАБОТАЕТ"
else
  echo "ИГРА ЗАКРЫЛАСЬ"; cat "$OUT/logcat.txt" | tail -80; exit 1
fi
