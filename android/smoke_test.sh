#!/usr/bin/env bash
# Быстрая проверка APK на эмуляторе Android (GitHub Actions): ставит игру, запускает,
# нажимает «Старт», ставит на паузу и снимает экран на каждом шаге.
set -x
APK="${1:-build-android/TurboKart.apk}"
OUT="${2:-smoke}"
PKG=com.muhammadpain.turbokart
mkdir -p "$OUT"
timeout 120 adb install -r "$APK" || exit 1
timeout 20 adb logcat -c
timeout 30 adb shell am start -n "$PKG/.MainActivity"
sleep 40
timeout 60 adb exec-out screencap -p > "$OUT/1_menu.png"
read W H < <(timeout 10 python3 -c "import struct,sys;d=open('$OUT/1_menu.png','rb').read(24);w,h=struct.unpack('>II',d[16:24]);print(max(w,h),min(w,h))")
echo "screen ${W}x${H}"
# кнопка «СТАРТ»: по центру, 80 единиц интерфейса от низа (интерфейс высотой 720)
timeout 30 adb shell input tap $((W/2)) $((H - H*80/720))
sleep 25
timeout 60 adb exec-out screencap -p > "$OUT/2_race.png"
# «назад» = пауза
timeout 30 adb shell input keyevent KEYCODE_BACK
sleep 6
timeout 60 adb exec-out screencap -p > "$OUT/3_pause.png"
timeout 30 adb logcat -d -s raylib:V AndroidRuntime:E DEBUG:V libc:F ActivityManager:I > "$OUT/logcat.txt"
# в журнал сборки: сообщения игры и уменьшенные снимки экрана (base64), чтобы их можно было посмотреть без скачивания
echo "=== logcat ==="; tail -120 "$OUT/logcat.txt"
for f in "$OUT"/*.png; do
  python3 - "$f" <<'PY' || true
import sys, base64, io
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGB"); im.thumbnail((900, 900))
b = io.BytesIO(); im.save(b, "JPEG", quality=70)
print("=== SHOT", sys.argv[1], "===")
print(base64.b64encode(b.getvalue()).decode())
print("=== END ===")
PY
done
if timeout 20 adb shell pidof "$PKG"; then
  echo "ИГРА РАБОТАЕТ"
else
  echo "ИГРА ЗАКРЫЛАСЬ"; cat "$OUT/logcat.txt" | tail -80; exit 1
fi
